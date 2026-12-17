#include "demi/runtime/scripting/bindings/LuaNeuralBindings.h"
#include "demi/runtime/scripting/LuaScriptHost.h"
#include <sol/sol.hpp>

namespace demi::runtime {
namespace {
using namespace neural;
using Result = std::tuple<sol::object, sol::object>;
Result failure(lua_State *state, const std::string &error) {
  return {sol::make_object(state, sol::nil), sol::make_object(state, error)};
}
struct RequestHandle {
  std::shared_ptr<InferenceOperation> operation;
  ~RequestHandle() {
    if (operation) {
      operation->cancel();
    }
  }
};
sol::table tensorTable(lua_State *state, const TensorMap &tensors) {
  sol::state_view lua(state);
  sol::table result = lua.create_table();
  for (const auto &[name, tensor] : tensors) {
    result[name] = tensor;
  }
  return result;
}
sol::table signatureTable(lua_State *state, const ModelSignature &signature) {
  sol::state_view lua(state);
  sol::table result = lua.create_table();
  auto specs = [&](const std::vector<TensorSpec> &values) {
    sol::table list = lua.create_table();
    for (const auto &spec : values) {
      sol::table entry = lua.create_table();
      entry["name"] = spec.name;
      entry["dtype"] = std::string(dtypeName(spec.dtype));
      entry["shape"] = sol::as_table(spec.shape);
      entry["symbols"] = sol::as_table(spec.symbols);
      list.add(entry);
    }
    return list;
  };
  result["inputs"] = specs(signature.inputs);
  result["outputs"] = specs(signature.outputs);
  return result;
}
} // namespace
void LuaNeuralBindingModule::install(LuaScriptHost &host,
                                     lua_State *state) const {
  sol::state_view lua(state);
  lua.new_usertype<Tensor>(
      "NeuralTensor", sol::no_constructor, "dtype",
      [](const Tensor &tensor) {
        return std::string(dtypeName(tensor.dtype()));
      },
      "shape",
      [](const Tensor &tensor) { return sol::as_table(tensor.shape()); },
      "device", [](const Tensor &tensor) { return tensor.device().provider; },
      "byte_count", &Tensor::byteCount, "bytes",
      [](const Tensor &tensor) {
        const auto bytes = tensor.bytes();
        return std::string(reinterpret_cast<const char *>(bytes.data()),
                           bytes.size());
      },
      "readback", &Tensor::readback);
  lua.new_usertype<Model>(
      "NeuralModel", sol::no_constructor, "signature",
      [](const Model &model, sol::this_state state) {
        return signatureTable(state, model.signature());
      },
      "execution_info",
      [](const Model &model, sol::this_state state) {
        sol::state_view lua(state);
        sol::table info = lua.create_table();
        const auto &execution = model.executionInfo();
        info["requested_provider"] = execution.requested_provider;
        info["actual_provider"] = execution.actual_provider;
        info["cpu_fallback"] = execution.cpu_fallback;
        info["fallback_reason"] = execution.fallback_reason;
        info["resident_tensors"] = execution.resident_tensors;
        info["transfer_reason"] = execution.transfer_reason;
        return info;
      },
      "upload", &Model::upload);
  lua.new_usertype<RequestHandle>(
      "NeuralRequest", sol::no_constructor, "done",
      [](const RequestHandle &handle) {
        return handle.operation->completion()->ready();
      },
      "cancel", [](RequestHandle &handle) { handle.operation->cancel(); },
      "timing",
      [](const RequestHandle &handle, sol::this_state state) {
        sol::state_view lua(state);
        auto result = lua.create_table();
        const auto timing = handle.operation->timing();
        result["queue_ms"] = timing.queueMilliseconds;
        result["execution_ms"] = timing.executionMilliseconds;
        result["execution_complete"] = timing.executionComplete;
        return result;
      },
      "tag",
      [](const RequestHandle &handle, sol::this_state state) {
        sol::state_view lua(state);
        auto result = lua.create_table();
        const auto tag = handle.operation->tag();
        result["epoch"] = tag.epoch;
        result["sequence"] = tag.sequence;
        result["label"] = tag.label;
        return result;
      },
      "result",
      [](const RequestHandle &handle, sol::this_state state) -> Result {
        if (const auto result = handle.operation->result()) {
          return {sol::make_object(state, tensorTable(state, *result)),
                  sol::make_object(state, sol::nil)};
        }
        const auto error = handle.operation->error();
        if (!error.empty()) {
          return failure(state, error);
        }
        return {sol::make_object(state, sol::nil),
                sol::make_object(state, sol::nil)};
      });
  lua["NeuralTensor"] = sol::nil;
  lua["NeuralModel"] = sol::nil;
  lua["NeuralRequest"] = sol::nil;
  auto module = lua.create_named_table("Neural");
  module.set_function(
      "tensor",
      [](const std::string &dtype, std::vector<std::int64_t> shape,
         const std::string &bytes, sol::this_state state) -> Result {
        try {
          auto tensor = Tensor::fromBytes(
              parseDType(dtype), std::move(shape),
              std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
          return {sol::make_object(state, std::move(tensor)),
                  sol::make_object(state, sol::nil)};
        } catch (const std::exception &error) {
          return failure(state, error.what());
        }
      });
  module.set_function(
      "model", [&host](const std::string &id, sol::this_state state) -> Result {
        auto model = host.neuralService().model(id);
        if (!model) {
          return failure(
              state,
              "Model is not resident; load its asset with demi.assets first.");
        }
        return {sol::make_object(state, std::move(model)),
                sol::make_object(state, sol::nil)};
      });
  module.set_function("epoch",
                      [&host] { return host.neuralService().epoch(); });
  module.set_function(
      "submit",
      [&host](std::shared_ptr<Model> model, sol::table inputTable,
              sol::optional<std::vector<std::string>> outputs,
              sol::optional<sol::table> metadata,
              sol::this_state state) -> Result {
        try {
          TensorMap inputs;
          for (const auto &entry : inputTable) {
            if (!entry.first.is<std::string>() || !entry.second.is<Tensor>()) {
              return failure(
                  state,
                  "Inputs must map tensor names to immutable Neural tensors.");
            }
            inputs.emplace(entry.first.as<std::string>(),
                           entry.second.as<Tensor>());
          }
          RequestTag tag;
          if (metadata) {
            tag.epoch = metadata->get_or("epoch", std::uint64_t{0});
            tag.sequence = metadata->get_or("sequence", std::uint64_t{0});
            tag.label = metadata->get_or("label", std::string{});
          }
          auto handle = std::make_shared<RequestHandle>();
          handle->operation = host.neuralService().submit(
              std::move(model), std::move(inputs),
              outputs.value_or(std::vector<std::string>{}), std::move(tag));
          return {sol::make_object(state, std::move(handle)),
                  sol::make_object(state, sol::nil)};
        } catch (const std::exception &error) {
          return failure(state, error.what());
        }
      });
}
} // namespace demi::runtime
