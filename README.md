# A Model Inside a Model

**An LLM Learns to Run a Predictive Compressor by Hand**

Can a language model carry out a long, exact computation with no code and no calculator? This repository holds a paper that tests the question, together with everything needed to check it: the plain-English specification the model worked from, every number it wrote down, and the compiled reference those numbers were graded against.

Paper: [`a-model-inside-a-model.pdf`](a-model-inside-a-model.pdf)

## The experiment

`lpaq1` is a context-mixing data compressor by Matt Mahoney. It is itself a small predictive model: six adaptive predictors and a neural mixer that learns online, feeding a 32-bit arithmetic coder.

We reduced it to a form that can be worked by hand (`lpaq1e`) and described that form in 307 lines of English with formulas and tables but no code. Claude Opus sub-agents were given only that description. Nothing was trained, and the agents were told not to run code. They encoded and decoded short texts by written arithmetic, recording 59 intermediate values for every bit in a ledger. A compiled reference then graded every value.

## Results

| | |
|---|---|
| Runs | 16, across four reasoning-effort settings |
| Bits graded | 648 (38,232 values) |
| Tasks that ran to completion | 13 of 13 returned the exact bytes or text |
| High and extra-high effort | 0 wrong values in 336 bits |
| Low and medium effort | 5 slips in 312 bits, 3 of which corrupted later state |

Every slip was a local arithmetic or copying error. None was a misreading of the algorithm. The effect of effort is suggestive rather than settled (exact test, p = 0.025, on five slips), and nothing longer than 12 characters was run end to end. The paper's Limitations section lists the rest.

## What is here

| Folder | Contents |
|---|---|
| `skill/SKILL.tested.md` | The 307-line specification every agent read |
| `skill/SKILL.md` | The published skill: the tested text plus five clarifying sentences and a short testing note |
| `runs/` | One folder per run (`r1` to `r6`, by effort), with the ledgers exactly as the agents wrote them |
| `runs/usage.csv` | Tokens, tool calls and wall time for each run, as the harness reported them |
| `runs/analysis.json` | Grading summary for each run |
| `reference/lpaq1e.cpp` | The reduced reference coder, derived from lpaq1 |
| `checker/spec.py` | A second implementation written from the English text, and the grader |

The rounds:

| Round | Task | Bits | Effort |
|---|---|---|---|
| 1 | Encode `hi` | 16 | all four |
| 2 | Encode `no no no` | 64 | all four |
| 3 | Decode 8 bytes to `zk zk zk` | 64 | all four |
| 4 | Handoff: resume another agent's run and encode ` yes` | 32 | high |
| 5 | Deep state: resume 88 characters into a sentence | 16 | low, high |
| 6 | Recovery: resume the stopped round-3 decode | 48 | medium |

`runs/r4` and `runs/r6-medium` begin with the ledger files their agents were given to resume from.

## Check it yourself

Build the reference coder:

```
g++ -O2 -o lpaq1e reference/lpaq1e.cpp
./lpaq1e c input.txt output.bin
./lpaq1e d output.bin roundtrip.txt
```

Grade any ledger against the second implementation (Python 3, no dependencies):

```
cd checker
python3 spec.py check enc "hi" ../runs/r1-high
python3 spec.py check enc "no no no" ../runs/r2-low
python3 spec.py check dec 088586A709B44A43 ../runs/r3-xhigh
```

The output names the first wrong value, if any, and says whether the final answer matched. Encode or decode directly with `python3 spec.py enc "text"` and `python3 spec.py dec HEXBYTES`.

To try the task with a model, give it `skill/SKILL.md`, a short text, and no code tools.

## Credits and license

Conceived and directed by Reed Mayhew. The specification, reference coder, grader, experiments, figures and paper draft were produced by Claude Fable 5.2, an AI model made by Anthropic, at their direction. The agents under test were instances of Claude Opus.

lpaq1 is the work of Matt Mahoney and is distributed under the GNU General Public License. `reference/lpaq1e.cpp` is derived from it and carries the same license.

This is a preprint and has not been peer reviewed.
