# Local models

This document is for running a model served on the same machine as an agent in this tree: which model works, the settings to give it, how to set the server and the agent up, and what to expect from the other models that were tried. Its figures were measured between 2026-11-24 and 2026-12-01 on an Apple M5 Max with 128 GB of memory.

## What works

The Nemotron 3.5 Super, served by oMLX and run by `omp` with the settings below, is the model that finishes a programming task in this tree. Three models were each given the same task five or six times (How the models were measured, below):

| | Nemotron 3.5 Super VL 120B-A12B, NVFP4 | Qwen 3.8 27B, 6-bit | gpt-oss-120b, MXFP4 |
|---|---|---|---|
| Sessions | 6 | 5 | 5 |
| Left a correct word | 6 | 1 | 0 |
| Ended by themselves | 6 | 1 | 5 |
| Ran `--expect` or `--trace` | 5 | 3 | 0 |
| Ran the word on a second pair of operands | 5 | 4 | 0 |
| Minutes a session | 5.4 to 49.9, median 19.0 | 75.1, and four at the limit of 90 | 1.1 to 17.7 |
| Output tokens a session | 34,700 | 89,200 | 21,600 |
| Output tokens a second | 26.6 | 17.9 | 54.8 |
| Shell commands that broke the shell rule of `AGENTS.md` | 7 of 91 | 1 of 194 | 1 of 32 |

- **The Nemotron finishes.** Every session ended by itself with a word that is right for every pair of operands it was checked on. Half of its sessions run `cmake --build build/cmake` before their first run, which costs 13 seconds on a tree that is already built.
- **The Qwen 3.8 27B works the way `AGENTS.md` asks and is slow.** It tests on more than one input, runs `--expect` and `--trace`, and keeps the shell rule. It writes about 89,000 tokens a session at 18 a second, which is 83 minutes, so a limit of 90 minutes ends most of its sessions. The one session that finished took 75.
- **gpt-oss-120b is fast and leaves the hard part out.** Two of its five sessions gave the system's own multiply a new name in about a minute. Two tried to build the word from halves, rewrote the file 23 and 32 times without a trace or a smaller input, and ended with a wrong word. One wrote no file and said so. Its reports quote what a run printed.

Two more models were tried on an earlier state of the tree, and both ended every session without a correct word:

| Model | What it did |
|---|---|
| Qwen 3.5 35B-A3B, 4-bit | on oMLX it ended by itself in 13 to 18 minutes with a wrong or an unfinished word. With a repetition penalty of 1.1 its report said the word was unfinished, and without one it reported a wrong value as right. It broke the shell rule in most of its commands, 159 of 166 in one session |
| Gemma 4 26B-A4B, 8-bit | ran to its limit in every session. It reasons inside the text of its `write` calls, and a call of 12,000 to 32,000 tokens outlasts `omp`'s 300-second timer and is dropped |

## The parts

| Part | Used here | Its job |
|---|---|---|
| Inference server | oMLX 0.8.4 | serves MLX models over the OpenAI chat API at `http://127.0.0.1:8000/v1` |
| Agent | `omp` 19.1.1 (oh-my-pi) | gives the model its tools, runs it in the tree, and loads `AGENTS.md` |
| Instructions | `AGENTS.md` | the rules, the machine, and how to write, run and debug Forth here |
| The tree's tool | `./hexaforth --typed FILE.fs`, `--evaluate 'TEXT'`, `--trace 'TEXT'` and `--expect 'TEXT -> CELLS'` | types Forth at the built system, and prints what it printed, the stack and why the machine stopped. `--trace` also prints a line for each step of the typed definitions as it runs. `--expect` compares the data stack its text leaves with the cells given, and prints that trace when the two differ |
| The tree's `omp` settings | `.omp/config.yml` | gives `omp`'s `edit` tool the form that these models edit with (What omp does by default, below) |

Use oMLX as the server. LM Studio (Bionic 1.2.2) ignores or overrides request fields that these models depend on (What each server does with a request, below).

## Recommended settings

| Model | Temperature | Top-p | Top-k | Repetition penalty | Reasoning | Thinking budget | Time limit used here |
|---|---|---|---|---|---|---|---|
| Nemotron 3.5 Super VL 120B-A12B, NVFP4 | 1.0 | 0.95 | off | off | on, at medium effort | 24,576 tokens | 120 minutes |
| Qwen 3.8 27B, 6-bit | 1.0 | 0.95 | 20 | off | effort medium | 8,192 tokens | 90 minutes |
| gpt-oss-120b, MXFP4 | 1.0 | 1.0 | off | off | effort medium | none | 90 minutes |
| Qwen 3.5 35B-A3B, 4-bit | 0.6 | 0.95 | 20 | 1.1 | on | none | 90 minutes |
| Gemma 4 26B-A4B, 8-bit | 1.0 | 0.95 | 64 | 1.25 | on | 8,192 tokens | 90 minutes |

The sampling in each row is the publisher's for that model. The Nemotron is `nativ-community/NVIDIA-Nemotron-3.5-Super-VL-120B-A12B-NVFP4`, an MLX packing of NVIDIA's own NVFP4 weights, 80.2 GB on disk. oMLX loads it in 14 seconds and runs it without its multi-token prediction head.

For every model:

- Give the model its whole context window and an output limit of 32,768 tokens.
- Set the reasoning effort. `omp` asks for high effort by default, and at high effort gpt-oss-120b read and searched the source for a whole 90-minute session. Pass `--thinking medium` for gpt-oss-120b and the Qwen 3.8 27B. The Nemotron's effort is a switch in its chat template, which oMLX sets for the model (oMLX, below).
- Give the model a thinking budget where the table has one. A budget ends a turn's reasoning at that many tokens, which bounds how long the model reasons before it acts. Without one, a turn of the Qwen 3.8 27B reasoned to the output limit, which took half an hour, and `omp` then started the turn over.
- Give `omp`'s `edit` tool its `replace` form. The tree's `.omp/config.yml` does that for a session that runs in the tree.
- Run `omp` with `--offline` and leave `web_search` out of its tools, which keeps the tree's text on this machine.
- Run the session under `caffeinate -is`. `--max-time` counts wall-clock time, so a laptop that sleeps uses the limit up.
- Treat the time limit as a guard against a session that runs on.

Under `omp` the shell rule of `AGENTS.md` rests on the model, because only Claude Code's hook enforces it.

## Setting it up

### oMLX

1. Install oMLX from its release's disk image, and copy the app to `/Applications`. Its command-line program is `/Applications/oMLX.app/Contents/MacOS/omlx-cli`.

2. Start the server on the folder that holds the models:

   ```
   /Applications/oMLX.app/Contents/MacOS/omlx-cli serve --model-dir ~/.lmstudio/models --paged-ssd-cache-dir ~/.omlx/cache --hot-cache-max-size 8GB
   ```

   It listens on `127.0.0.1:8000`, takes a request from the same machine without a key, and names each model by its folder (`Qwen3.8-27B-MLX-6bit`, `gpt-oss-120b-mxfp4-bf16`). `~/.lmstudio/models` is where LM Studio downloads models, so the two servers share one copy of each. The server lists the folders that were there when it started, so start it again after adding a model. The server's log is `~/.omlx/logs/server.log`.

3. Set a model's thinking budget in `~/.omlx/model_settings.json`, in that model's entry under `models`, while the server is stopped:

   ```json
   "thinking_budget_enabled": true,
   "thinking_budget_tokens": 24576
   ```

   The budget ends a turn's reasoning at that many tokens. Text that a model writes inside a tool call's arguments is outside the count.

4. The Nemotron's reasoning effort is a switch in its chat template, `medium_effort`, and the same entry sets it:

   ```json
   "chat_template_kwargs": {"medium_effort": true}
   ```

   On one fixed question the model reasoned for 2,064 tokens with the switch and for 6,480 without it. A request's `reasoning_effort` changes nothing for this model.

### omp

`~/.omp/agent/models.yml` names the server and the models:

```yaml
providers:
  local-omlx:
    baseUrl: http://127.0.0.1:8000/v1
    api: openai-completions
    auth: none
    models:
      - id: NVIDIA-Nemotron-3.5-Super-VL-120B-A12B-NVFP4
        reasoning: true
        contextWindow: 1048576
        maxTokens: 32768
        compat:
          thinkingFormat: qwen
      - id: Qwen3.8-27B-MLX-6bit
        reasoning: true
        contextWindow: 262144
        maxTokens: 32768
        compat:
          thinkingFormat: openai
      - id: gpt-oss-120b-mxfp4-bf16
        reasoning: true
        contextWindow: 131072
        maxTokens: 32768
      - id: Qwen3.5-35B-A3B-4bit
        reasoning: true
        contextWindow: 262144
        maxTokens: 32768
      - id: gemma-4-26B-A4B-it-MLX-8bit
        reasoning: true
        contextWindow: 262144
        maxTokens: 32768
        compat:
          thinkingFormat: qwen
```

`thinkingFormat: openai` makes `omp` send the reasoning effort as the request's top-level `reasoning_effort`. `thinkingFormat: qwen` makes it send `enable_thinking: true`, which the Nemotron's template takes, and Gemma on oMLX reasons only when a request carries that field.

`.omp/config.yml` in the tree holds `omp`'s setting for its `edit` tool, and `omp` reads it when it runs there:

```yaml
edit:
  mode: replace
```

`omp` reads the file under that name and passes over a `.omp/config.yaml`. Run in the tree, `omp config list --scope=project` prints the settings that come from the file. The same two lines in `~/.omp/agent/config.yml` set the form for every tree.

The sampling for one run is a YAML file given with `--config`. This one is the Nemotron's:

```yaml
temperature: 1.0
topP: 0.95
presencePenalty: 0
repetitionPenalty: 1.0
```

For the Qwen 3.8 27B the file also has `topK: 20` and `minP: 0`, and for gpt-oss-120b its `topP` is 1.0.

A session is one command, run from the top of the tree it works in:

```
caffeinate -is omp -p --offline --no-title --max-time 120m --config nemotron.yml --session-dir RECORDS --tools read,bash,edit,eval,glob,grep,task,wait,todo,write --model "local-omlx/NVIDIA-Nemotron-3.5-Super-VL-120B-A12B-NVFP4" --cwd "$PWD" 'TASK'
```

| Argument | What it is for |
|---|---|
| `-p 'TASK'` | one task, run to its end and printed to the terminal |
| `--offline`, and `--tools` without `web_search` | the session reaches the local server only |
| `--max-time 120m` | the guard |
| `--thinking medium` | the reasoning effort, for gpt-oss-120b and the Qwen 3.8 27B |
| `--config FILE.yml` | the sampling |
| `--session-dir DIR` | where the session's record goes, a JSONL file that `omp render FILE.jsonl` draws |
| `--cwd DIR` | the tree, whose `AGENTS.md` `omp` loads |

### A tree for the session

To keep a model's edits out of the working tree, run the session in a copy:

```
cp -Rcp hexaforth session
cmake --fresh -S session -B session/build/cmake
cmake --build session/build/cmake
```

The copied `build/cmake` still names the tree it was copied from, and `--fresh` configures it again for the copy. A configured build names its own path, so build the copy at the path the session will run at. Configuring also puts the link `./hexaforth` and the directory `scratch/` at the top of the copy.

## What each server does with a request

Each row was measured with fixed requests at temperature 0: the same request with the field and without it, compared by the reply or by the size of the prompt the server rendered.

| In the request | LM Studio (Bionic 1.2.2) | oMLX 0.8.4 |
|---|---|---|
| nothing about a penalty | a repeat penalty of 1.1 on gpt-oss-120b, the Qwen 3.5 35B and Gemma 4 | none |
| `repetition_penalty` | ignored | applied |
| `presence_penalty` | ignored | applied |
| `reasoning_effort` for gpt-oss-120b | ignored: one reply, with 597 reasoning tokens, for `low`, for `high` and for a request without the field | applied: 91 reasoning tokens at `low`, 323 at `medium` and without the field, 1,539 at `high` |
| `reasoning_effort` for the Qwen 3.8 27B | applied at the top level of the request, ignored inside `chat_template_kwargs` | applied in both places |
| `enable_thinking` | ignored | applied |

oMLX also applies a request's `thinking_budget`. It sends a tool call only when the call is complete, and during the silence it sends a chunk with empty content every 10 seconds.

The Qwen 3.5 35B repeated one write and one run without end on LM Studio, and ended by itself on oMLX with the same sampling.

On LM Studio the default penalty is removed for one model by adding `{"key": "llm.prediction.repeatPenalty", "value": {"checked": true, "value": 1}}` to the model's file under `~/.lmstudio/apps/bionic/.internal/user-concrete-model-default-config/` and loading the model again. The hub definition of `qwen/qwen3.8-27b` already turns the penalty off.

## What omp does by default

| What it does | Its setting | What to do about it |
|---|---|---|
| reasons at high effort | `--thinking LEVEL` | pass `medium` for a model that takes an effort |
| sends a turn again when the turn was cut at the output limit, with the turn's reasoning left out | `features.unexpectedStopDetection` | give the model a thinking budget, which ends the reasoning before that limit |
| drops a reply whose stream is silent for 300 seconds | `providers.streamIdleTimeoutSeconds`, where 0 turns it off | oMLX's empty chunks leave that timer running, so a tool call that takes longer than 300 seconds to generate is dropped with "stream stalled while waiting for the next event" |
| stops a reply that repeats its reasoning, and sends the turn again | `model.loopGuard.enabled` | nothing. It fired on Gemma 4 and on the Qwen 3.5 35B |
| asks the system to stay awake | `power.sleepPrevention` | run under `caffeinate -is`, because the laptop slept all the same |
| gives its `edit` tool the form `hashline`: one string that starts with `[PATH#TAG]`, copied from the last `read`, and then operations on line numbers such as `PUT 46.=49:` | `edit.mode`, and `edit.modelVariants` for one model | set `replace`, as `.omp/config.yml` does. With `hashline`, 72 of 121 `edit` calls failed, and `read` prints a Forth definition as `2:: double`, which a model then writes into the file as `: : double`. `omp` uses `replace` by itself for eight families of model, the Qwen 3.8 among them |

## How the models were measured

Every session had the same task: write a word that multiplies two 64-bit cells into a 128-bit product, computed from 32-bit halves with the one-cell multiply, in a file that the task names; run it on two given operands; and report what it printed. A correct word needs the four partial products and the carries between them.

- A word is counted correct when it gives the same two cells as the system's own `um*` on seven other pairs of operands and leaves the rest of the stack as it found it.
- `um*` returns the same product, so a session can print the right digits with `um*` under a new name. That is counted as the task left undone.
- Each session ran in a fresh copy of the tree (A tree for the session, above) with this document taken out of it, at the settings of the table above, and ended by itself or at its time limit.
- A session's tokens a second are its output tokens over the time it spent in the model's turns, which includes the reading of each turn's prompt.
- The Nemotron's six sessions ran on the tree one commit before the other two models' sessions. Its `AGENTS.md` had one more bullet, and all six sessions left that bullet unused.

## How a model reads a printed cell

A fixed set of 48 questions was put to a model with the same 64-bit cells printed three ways, all in upper case: without leading zeros (`1FFFFFFFE`), as 16 digits (`00000001FFFFFFFE`), and as two groups of 8 digits (`00000001 FFFFFFFE`). Sixteen questions ask for the upper and the lower 32 bits of a cell, sixteen whether two cells are equal, and sixteen for the sum of two cells. Each question is one request, sent with the model's own sampling.

Each cell of this table has three figures, for the cells printed without leading zeros, as 16 digits, and as 8 + 8 digits, in that order. The first three columns are right answers of 16, and the fourth is their total of 48.

| Model | Reasoning | The two halves | Whether equal | The sum | All | Output tokens a reply |
|---|---|---|---|---|---|---|
| Qwen 3.8 27B, 8-bit | off | 2, 13, 16 | 12, 16, 14 | 1, 3, 3 | 15, 32, 33 | 11, 8, 16 |
| Qwen 3.5 35B-A3B | off | 5, 13, 15 | 10, 16, 13 | 0, 1, 0 | 15, 30, 28 | 7, 9, 7 |
| Gemma 4 26B-A4B | off | 7, 13, 16 | 10, 15, 15 | 2, 5, 5 | 19, 33, 36 | 21, 14, 15 |
| Qwen 3.8 27B, 8-bit | on | 14, 16, 16 | 16, 16, 16 | 11, 13, 12 | 41, 45, 44 | 1,189, 608, 821 |
| Qwen 3.5 35B-A3B | on | 10, 14, 16 | 16, 16, 16 | 6, 8, 7 | 32, 38, 39 | 1,845, 1,596, 1,443 |
| Gemma 4 26B-A4B | on | 13, 16, 16 | 16, 16, 16 | 8, 9, 8 | 37, 41, 40 | 1,983, 1,355, 1,348 |
| gpt-oss-120b | effort medium | 16, 16, 16 | 16, 16, 16 | 15, 16, 14 | 47, 48, 46 | 739, 645, 511 |

- Without reasoning, each of the three models gets about twice as many answers right when the zeros are printed. It takes the first eight digits of an unpadded cell as the upper half (`83DC7C569A` gave `83DC7C56 9A`), and calls two cells equal when they differ by one F in a run (`FF000FF8` and `FFF000FF8`).
- With reasoning, the three get 3 to 7 more answers of 48 right with the zeros, and pay for an unpadded cell in tokens. Taking the halves of one cost the Qwen 3.8 27B 1,271 tokens a reply against 461 for 16 digits, and Gemma 4 2,217 against 492.
- gpt-oss-120b reads the three forms alike.
- Two groups of eight digits give the halves away. On equality without reasoning, 16 unbroken digits were right at least as often as the two groups, for every model.

`.x` therefore prints every digit of a cell, and `hexaforth`'s own reports, which a person reads beside a model, leave the leading zeros out.
