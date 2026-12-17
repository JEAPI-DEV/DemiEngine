#include "demi/learning/EpisodeEnvironment.h"

#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>

#include <cstring>
#include <stdexcept>

namespace py = pybind11;
namespace {
using Json = nlohmann::json;
using demi::learning::EpisodeEnvironment;

Json fromPython(py::handle value) {
  if (value.is_none()) {
    return nullptr;
  }
  if (py::isinstance<py::bool_>(value)) {
    return value.cast<bool>();
  }
  if (py::isinstance<py::int_>(value)) {
    return value.cast<std::int64_t>();
  }
  if (py::isinstance<py::float_>(value)) {
    return value.cast<double>();
  }
  if (py::isinstance<py::str>(value)) {
    return value.cast<std::string>();
  }
  if (py::isinstance<py::dict>(value)) {
    Json result = Json::object();
    for (const auto &[key, child] : value.cast<py::dict>()) {
      if (!py::isinstance<py::str>(key)) {
        throw std::invalid_argument("Episode dictionary keys must be strings.");
      }
      result[key.cast<std::string>()] = fromPython(child);
    }
    return result;
  }
  if (py::isinstance<py::list>(value) || py::isinstance<py::tuple>(value)) {
    Json result = Json::array();
    for (auto child : value.cast<py::sequence>()) {
      result.push_back(fromPython(child));
    }
    return result;
  }
  if (py::isinstance<py::array>(value) ||
      py::isinstance(value, py::module_::import("numpy").attr("generic"))) {
    return fromPython(value.attr("tolist")());
  }
  throw std::invalid_argument("Episode values must be JSON-compatible scalars, "
                              "arrays or dictionaries.");
}

py::object toPython(const Json &value) {
  if (value.is_null()) {
    return py::none();
  }
  if (value.is_boolean()) {
    return py::bool_(value.get<bool>());
  }
  if (value.is_number_unsigned()) {
    return py::int_(value.get<std::uint64_t>());
  }
  if (value.is_number_integer()) {
    return py::int_(value.get<std::int64_t>());
  }
  if (value.is_number_float()) {
    return py::float_(value.get<double>());
  }
  if (value.is_string()) {
    return py::str(value.get<std::string>());
  }
  if (value.is_array()) {
    py::list result;
    for (const auto &child : value) {
      result.append(toPython(child));
    }
    return std::move(result);
  }
  py::dict result;
  for (const auto &[name, child] : value.items()) {
    result[py::str(name)] = toPython(child);
  }
  return std::move(result);
}

py::object observation(const demi::learning::EpisodeResult &result,
                       const std::string &imageKey) {
  auto value = toPython(result.observation);
  if (result.image) {
    const auto &image = *result.image;
    py::array_t<std::uint8_t> pixels({static_cast<py::ssize_t>(image.height),
                                      static_cast<py::ssize_t>(image.width),
                                      py::ssize_t{3}});
    std::memcpy(pixels.mutable_data(), image.rgb.data(), image.rgb.size());
    value.cast<py::dict>()[py::str(imageKey)] = std::move(pixels);
  }
  return value;
}

struct Environment {
  std::string imageKey;
  EpisodeEnvironment native;
  explicit Environment(demi::learning::EpisodeConfig config)
      : imageKey(config.imageKey), native(std::move(config)) {}
};
} // namespace

PYBIND11_MODULE(_demi_learning, module) {
  module.doc() =
      "Real DemiEngine episode stepping; Python owns learning, not simulation.";
  py::class_<Environment>(module, "EpisodeEnvironment")
      .def(
          py::init([](const std::string &project, const std::string &taskModule,
                      const std::string &storageRoot,
                      std::uint32_t ticksPerAction, std::uint64_t maximumSteps,
                      py::object camera, py::object context) {
            demi::learning::EpisodeConfig config{.project = project,
                                                 .taskModule = taskModule,
                                                 .storageRoot = storageRoot,
                                                 .ticksPerAction =
                                                     ticksPerAction,
                                                 .maximumSteps = maximumSteps};
            config.context =
                context.is_none() ? Json::object() : fromPython(context);
            if (!camera.is_none()) {
              const auto settings = fromPython(camera);
              if (!settings.is_object()) {
                throw std::invalid_argument(
                    "Camera configuration must be a dictionary.");
              }
              const auto width = settings.value("width", std::int64_t{64});
              const auto height = settings.value("height", std::int64_t{64});
              if (width <= 0 || height <= 0 || width > 65535 ||
                  height > 65535) {
                throw std::invalid_argument(
                    "Camera dimensions must be between 1 and 65535.");
              }
              config.camera = demi::runtime::render::CameraObservation2DConfig{
                  .width = static_cast<std::uint16_t>(width),
                  .height = static_cast<std::uint16_t>(height),
                  .respectFog = settings.value("respect_fog", true)};
              config.cameraEntity = settings.at("entity").get<std::string>();
              config.imageKey = settings.value("key", "rgb");
            }
            py::gil_scoped_release release;
            return std::make_unique<Environment>(std::move(config));
          }),
          py::arg("project"), py::arg("task_module"), py::arg("storage_root"),
          py::arg("ticks_per_action") = 1, py::arg("max_steps") = 1000,
          py::arg("camera") = py::none(), py::arg("context") = py::none())
      .def("describe",
           [](const Environment &env) {
             return toPython(env.native.describe());
           })
      .def(
          "reset",
          [](Environment &env, std::uint64_t seed, py::object options) {
            const auto nativeOptions =
                options.is_none() ? Json::object() : fromPython(options);
            demi::learning::EpisodeResult result;
            {
              py::gil_scoped_release release;
              result = env.native.reset(seed, nativeOptions);
            }
            return py::make_tuple(observation(result, env.imageKey),
                                  toPython(result.info));
          },
          py::arg("seed"), py::arg("options") = py::none())
      .def("step",
           [](Environment &env, py::object action) {
             const auto nativeAction = fromPython(action);
             demi::learning::EpisodeResult result;
             {
               py::gil_scoped_release release;
               result = env.native.step(nativeAction);
             }
             return py::make_tuple(observation(result, env.imageKey),
                                   result.reward, result.terminated,
                                   result.truncated, toPython(result.info));
           })
      .def("close", [](Environment &env) {
        py::gil_scoped_release release;
        env.native.close();
      });
}
