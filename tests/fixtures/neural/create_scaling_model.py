"""Original deterministic CNN + explicit recurrent-state load probe; no downloads."""
from pathlib import Path
import argparse
import torch

class Policy(torch.nn.Module):
    def __init__(self, hidden_size):
        super().__init__()
        self.vision = torch.nn.Sequential(torch.nn.Conv2d(3, 32, 5, 2), torch.nn.ReLU(),
            torch.nn.Conv2d(32, 64, 3, 2), torch.nn.ReLU(),
            torch.nn.Conv2d(64, 128, 3, 2), torch.nn.ReLU(), torch.nn.Flatten(),
            torch.nn.Linear(128 * 6 * 6, hidden_size), torch.nn.ReLU())
        self.recurrent = torch.nn.Linear(hidden_size * 2, hidden_size)
        self.action = torch.nn.Linear(hidden_size, 8)
    def forward(self, observation, state_in):
        state_out = torch.tanh(self.recurrent(torch.cat((self.vision(observation), state_in), 1)))
        return self.action(state_out), state_out

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('output', nargs='?', type=Path, default=Path(__file__).resolve().parents[3] / 'build/neural-scaling/scaling.onnx')
parser.add_argument('--hidden-size', type=int, default=256)
args = parser.parse_args()
if args.hidden_size <= 0:
    parser.error('--hidden-size must be positive')
torch.manual_seed(2841)
model = Policy(args.hidden_size).eval()
print('parameters', sum(parameter.numel() for parameter in model.parameters()))
path = args.output
path.parent.mkdir(parents=True, exist_ok=True)
torch.onnx.export(model, (torch.zeros(1, 3, 64, 64), torch.zeros(1, args.hidden_size)), path,
    input_names=['observation', 'state_in'], output_names=['action', 'state_out'],
    dynamic_axes={name: {0: 'agents'} for name in ['observation', 'state_in', 'action', 'state_out']},
    opset_version=18, dynamo=False)
print(path, path.stat().st_size)
