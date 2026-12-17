"""Generate tiny architecture-independent ONNX regression fixtures, not trained policies."""
from pathlib import Path
import onnx
from onnx import TensorProto, helper

ROOT = Path(__file__).resolve().parent

def save(name, nodes, inputs, outputs, initializers=()):
    graph = helper.make_graph(nodes, name, inputs, outputs, list(initializers))
    model = helper.make_model(graph, opset_imports=[helper.make_opsetid('', 18)], ir_version=10)
    onnx.checker.check_model(model)
    onnx.save(model, ROOT / (name + '.onnx'))

float2 = lambda name: helper.make_tensor_value_info(name, TensorProto.FLOAT, ['batch', 2])
save('recurrent', [helper.make_node('Add', ['observation', 'state_in'], ['action']),
                   helper.make_node('Identity', ['action'], ['state_out'])],
     [float2('observation'), float2('state_in')], [float2('action'), float2('state_out')])
types = [('scalar', TensorProto.FLOAT, []), ('tokens', TensorProto.INT64, [3]),
         ('pixels', TensorProto.UINT8, [4]), ('mask', TensorProto.BOOL, [2])]
save('typed_identity', [helper.make_node('Identity', [name], [name + '_out']) for name, _, _ in types],
     [helper.make_tensor_value_info(name, dtype, shape) for name, dtype, shape in types],
     [helper.make_tensor_value_info(name + '_out', dtype, shape) for name, dtype, shape in types])
save('unsupported_string', [helper.make_node('Identity', ['text'], ['out'])],
     [helper.make_tensor_value_info('text', TensorProto.STRING, [1])],
     [helper.make_tensor_value_info('out', TensorProto.STRING, [1])])
weight = helper.make_tensor('weight', TensorProto.FLOAT, [2], [1., 2.])
model = helper.make_model(helper.make_graph([helper.make_node('Add', ['observation', 'weight'], ['out'])],
    'external', [float2('observation')], [float2('out')], [weight]),
    opset_imports=[helper.make_opsetid('', 18)], ir_version=10)
# Explicit external initializer to ensure unsupported sidecars fail, never silently disappear.
weight = model.graph.initializer[0]
weight.ClearField('float_data')
weight.data_location = TensorProto.EXTERNAL
for key, value in [('location', 'weights.bin'), ('offset', '0'), ('length', '8')]:
    entry = weight.external_data.add(); entry.key = key; entry.value = value
(ROOT / 'external.onnx').write_bytes(model.SerializeToString())
print('Wrote ONNX regression models to', ROOT)

# A bounded-by-cancellation native workload, deliberately selected as CPU in tests.
body = helper.make_graph(
    [helper.make_node('Identity', ['condition_in'], ['condition_out']),
     helper.make_node('Add', ['carried', 'increment'], ['next'])],
    'cancellation_body',
    [helper.make_tensor_value_info('iteration', TensorProto.INT64, []),
     helper.make_tensor_value_info('condition_in', TensorProto.BOOL, []),
     helper.make_tensor_value_info('carried', TensorProto.FLOAT, [1, 2])],
    [helper.make_tensor_value_info('condition_out', TensorProto.BOOL, []),
     helper.make_tensor_value_info('next', TensorProto.FLOAT, [1, 2])],
    [helper.make_tensor('increment', TensorProto.FLOAT, [1, 2], [1., 1.])])
save('cancellable', [helper.make_node('Loop', ['iterations', 'condition', 'state_in'], ['state_out'], body=body)],
     [helper.make_tensor_value_info('state_in', TensorProto.FLOAT, [1, 2])],
     [helper.make_tensor_value_info('state_out', TensorProto.FLOAT, [1, 2])],
     [helper.make_tensor('iterations', TensorProto.INT64, [], [2**60]),
      helper.make_tensor('condition', TensorProto.BOOL, [], [True])])
