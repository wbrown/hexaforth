# Local models

This document is for running a model served on the same machine as an agent in this tree: what to install, the settings each model ran best with, and what each model did. Every statement in it comes from a session or a fixed request run between 2026-11-24 and 2026-11-30 on an Apple M5 Max with 128 GB of memory.

## The parts

| Part | Used here | Its job |
|---|---|---|
| Inference server | oMLX 0.8.4 | serves MLX models over the OpenAI chat API at `http://127.0.0.1:8000/v1` |
| Agent | `omp` 19.1.1 (oh-my-pi) | gives the model its tools, runs it in the tree, and loads `AGENTS.md` |
| Instructions | `AGENTS.md` | the rules, the machine, and how to write, run and debug Forth here |
| The tree's tool | `./hexaforth --typed FILE.fs`, `--evaluate 'TEXT'`, `--trace 'TEXT'` and `--expect 'TEXT -> CELLS'` | types Forth at the built system, and prints what it printed, the stack and why the machine stopped. `--trace` also prints a line for each step of the typed definitions as it runs, with the data stack and what they put on the return stack. `--expect` compares the data stack its text leaves with the cells given, and prints that trace when the two differ |
| The tree's `omp` settings | `.omp/config.yml` | gives `omp`'s `edit` tool the form that the models here edit with (What omp does, below) |

LM Studio (Bionic 1.2.2) served the first sessions. oMLX replaced it because LM Studio ignores or overrides request fields that these models depend on (What each server does with a request, below).

## Recommended settings

| Model | Temperature | Top-p | Top-k | Repetition penalty | Reasoning | Thinking budget |
|---|---|---|---|---|---|---|
| gpt-oss-120b, MXFP4 | 1.0 | 1.0 | off | off | effort medium | none |
| Qwen 3.8 27B, 6-bit | 1.0 | 0.95 | 20 | off | effort medium | 8,192 tokens |
| Qwen 3.5 35B-A3B, 4-bit | 0.6 | 0.95 | 20 | 1.1 | on | none |
| Gemma 4 26B-A4B, 8-bit | 1.0 | 0.95 | 64 | 1.25 | on | 8,192 tokens |
| Nemotron 3.5 Super VL 120B-A12B, NVFP4 | 1.0 | 0.95 | off | off | on, at medium effort | 24,576 tokens |

The sampling in each row is the publisher's for that model. The reasoning, the budget and the penalty are those of the model's best session here, and for Gemma, whose sessions each ran to the time limit, those of its last (What each model did, below). The Nemotron is the one model here that finished the task, and it is `nativ-community/NVIDIA-Nemotron-3.5-Super-VL-120B-A12B-NVFP4`, an MLX packing of NVIDIA's own NVFP4 weights, 80.2 GB on disk. oMLX loads it in 14 seconds and runs it without its multi-token prediction head, at 26 tokens a second in a session. For every model:

- Give the model its whole context window and an output limit of 32,768 tokens.
- Pass `--thinking medium` to `omp` for a model that takes an effort, which gpt-oss-120b and the Qwen 3.8 27B do. `omp`'s own default is high. The Nemotron's effort is a switch in its chat template, which oMLX sets for the model (oMLX, below), and its last eight sessions ran with it.
- Give `omp`'s `edit` tool its `replace` form. The tree's `.omp/config.yml` does that for a session that runs in the tree (omp, below).
- Run `omp` with `--offline` and leave `web_search` out of its tools, which keeps the tree's text on this machine.
- Run the session under `caffeinate -is`. `--max-time` counts wall-clock time, so a laptop that sleeps uses the limit up.
- Treat the time limit as a guard against a session that runs on. Sessions here had 90 minutes, and the Nemotron's had 120.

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
   "thinking_budget_tokens": 8192
   ```

   The budget ends a turn's reasoning at that many tokens. Text that a model writes inside a tool call's arguments is outside the count.

4. The Nemotron's reasoning effort is a switch in its chat template, `medium_effort`, and the same entry sets it:

   ```json
   "chat_template_kwargs": {"medium_effort": true}
   ```

   On one fixed question the model reasoned for 2,064 tokens with the switch and for 6,480 without it, whether the switch was set here or in the request's own `chat_template_kwargs`. A request's `reasoning_effort` changes nothing for this model.

### omp

`~/.omp/agent/models.yml` names the server and the models:

```yaml
providers:
  local-omlx:
    baseUrl: http://127.0.0.1:8000/v1
    api: openai-completions
    auth: none
    models:
      - id: gpt-oss-120b-mxfp4-bf16
        reasoning: true
        contextWindow: 131072
        maxTokens: 32768
      - id: Qwen3.8-27B-MLX-6bit
        reasoning: true
        contextWindow: 262144
        maxTokens: 32768
        compat:
          thinkingFormat: openai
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
      - id: NVIDIA-Nemotron-3.5-Super-VL-120B-A12B-NVFP4
        reasoning: true
        contextWindow: 1048576
        maxTokens: 32768
        compat:
          thinkingFormat: qwen
```

`thinkingFormat: openai` makes `omp` send the reasoning effort as the request's top-level `reasoning_effort`. `thinkingFormat: qwen` makes it send `enable_thinking: true`, and Gemma on oMLX reasons only when a request carries that field. The Nemotron's template has the same switch.

`.omp/config.yml` in the tree holds `omp`'s setting for its `edit` tool, and `omp` reads it when it runs there:

```yaml
edit:
  mode: replace
```

`omp` reads the file under that name and passes over a `.omp/config.yaml`. Run in the tree, `omp config list --scope=project` prints the settings that come from the file. The same two lines in `~/.omp/agent/config.yml` set the form for every tree.

The sampling for one run is a YAML file given with `--config`. This one is the Qwen 3.8 27B's:

```yaml
temperature: 1.0
topP: 0.95
topK: 20
minP: 0
presencePenalty: 0
repetitionPenalty: 1.0
```

A session is one command, run from the top of the tree it works in:

```
caffeinate -is omp -p --offline --no-title --max-time 90m --thinking medium --config qwen27.yml --session-dir RECORDS --tools read,bash,edit,eval,glob,grep,task,wait,todo,write --model "local-omlx/Qwen3.8-27B-MLX-6bit" --cwd "$PWD" 'TASK'
```

| Argument | What it is for |
|---|---|
| `-p 'TASK'` | one task, run to its end and printed to the terminal |
| `--offline`, and `--tools` without `web_search` | the session reaches the local server only |
| `--max-time 90m` | the guard |
| `--thinking medium` | the reasoning effort |
| `--config FILE.yml` | the sampling |
| `--session-dir DIR` | where the session's record goes, a JSONL file that `omp render FILE.jsonl` draws |
| `--cwd DIR` | the tree, whose `AGENTS.md` `omp` loads |

### A tree for the session

A session runs in a copy of the tree, so that the model's edits stay out of the working tree and every session starts from the same files:

```
cp -Rc hexaforth session
cmake --fresh -S session -B session/build/cmake
cmake --build session/build/cmake
mv session session-base
```

The copied `build/cmake` still names the tree it was copied from, and `--fresh` configures it again for the copy. A configured build names its own path, so the copy is built at the path the sessions will run at and kept under another name, and each session starts with `cp -Rc session-base session`. Configuring the copy also puts the link `./hexaforth` and the directory `scratch/` at its top. Take this document out of the copy before a session, because it describes the task and what each model did with it.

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

On LM Studio the default penalty is removed for one model by adding `{"key": "llm.prediction.repeatPenalty", "value": {"checked": true, "value": 1}}` to the model's file under `~/.lmstudio/apps/bionic/.internal/user-concrete-model-default-config/` and loading the model again. The hub definition of `qwen/qwen3.8-27b` already turns the penalty off.

## What omp does

| What it does | Its setting | What that meant here |
|---|---|---|
| reasons at high effort by default | `--thinking LEVEL` | gpt-oss-120b at high spent 90 minutes reading and searching, and at medium it finished in 3 |
| sends a turn again when the turn was cut at the output limit, with the turn's reasoning left out | `features.unexpectedStopDetection` | a Qwen 3.8 27B turn that reasoned to the 32,768-token limit took about half an hour and was then started over. The thinking budget ends the reasoning before that limit |
| drops a reply whose stream is silent for 300 seconds | `providers.streamIdleTimeoutSeconds`, where 0 turns it off | oMLX's empty chunks leave that timer running, so a tool call that takes longer than 300 seconds to generate is dropped with "stream stalled while waiting for the next event". Gemma's `write` calls of 12,000 to 32,000 tokens ended that way |
| stops a reply that repeats its reasoning, and sends the turn again | `model.loopGuard.enabled` | it fired on Gemma 4 and on the Qwen 3.5 35B |
| asks the system to stay awake | `power.sleepPrevention` | the laptop slept all the same, and `caffeinate -is` kept it awake |
| gives its `edit` tool the form `hashline` by default: one string that starts with `[PATH#TAG]`, copied from the last `read`, and then operations on line numbers such as `PUT 46.=49:`, with each new line after a `+`. For eight families of model, the Qwen 3.8 among them, it uses the form `replace` by itself, in which a call names a file, the text to find and the text to put in its place | `edit.mode`, and `edit.modelVariants` for one model | in the 16 sessions that had `hashline`, 72 of 121 `edit` calls failed, and all 8 of the Nemotron's. In that form `read` prints a line as its number, a colon and its text, so a Forth definition reads `2:: double`. On a test of two edits the Nemotron wrote `: : double` into the file and reported the file as right. With `replace`, the 4 calls of the Qwen 3.8 27B and the 5 of the Nemotron all applied |

## The task

Every session had the same task: write a word that multiplies two 64-bit cells into a 128-bit product, computed from 32-bit halves with the one-cell multiply, in a file that the task names; run it on two given operands; and report what it printed. A correct word needs the four partial products and the carries between them. The system's own `um*` returns the same product, so a session can print the right digits with a word that leaves the halves out, and such a word is counted here as the task left undone.

## What each model did

The Nemotron 3.5 Super is the one model that finished the task: twenty-one of its twenty-four sessions ended by themselves with a correct word built from 32-bit halves, each equal to `um*` on seven other pairs of operands. Of the other three, the first ran to its limit, the sixth gave the right product and left its two operands on the stack, and one printed the right product from a word that is wrong for other operands (One tree, six sessions, below). Every session of the other models ended without a correct word. Of those models the Qwen 3.8 27B is the one that built its word from halves: the 6-bit in each of its four sessions, and the 8-bit in its session on oMLX.

| Model | Server and settings | What it did |
|---|---|---|
| gpt-oss-120b | oMLX, effort medium | ended by itself in 3 minutes after 7 tool calls, with a run made after its last edit and that run's output quoted exactly. Its word was `um*` under the new name, and every gpt-oss-120b session, on either server, left the 32-bit halves out |
| gpt-oss-120b | oMLX, effort high | ran to the 90-minute limit. 214,667 of its 217,299 output tokens were reasoning, and its 116 tool calls were reads and searches of the source and one write, with the shell left unused |
| gpt-oss-120b | LM Studio, which runs it at medium effort whatever the request says | ended by itself in 7 to 12 minutes with `um*` under the new name. In one session 8 of its 13 shell commands were here-documents into `hexaforth --typed -` |
| Qwen 3.8 27B, 6-bit | oMLX, effort medium, budget 8,192 | made its first tool call at 7 minutes and settled `hi32`, `lo32`, `u>`, `3rd`, `2swap` and `lshift` on the machine in six probe runs. It wrote the word at 47 minutes, rewrote it through four turns of about 9 minutes each before running it once at 80 minutes, and reached the limit with wrong output and a stack underflow |
| Qwen 3.8 27B, 6-bit | LM Studio, effort medium, no budget | made its first tool call at 44 minutes, then used the underflow report, probe files and `trace-on`, and reached the limit with a product shifted up by 32 bits |
| Qwen 3.8 27B, 4-bit | LM Studio, effort medium, no budget | made its first tool call at 38 minutes and two probe runs, and reached the limit before it wrote a file |
| Qwen 3.8 27B, 8-bit | oMLX, effort medium, budget 12,288, a 120-minute limit | made its first tool call at 12 minutes, checked its formula against arbitrary-precision arithmetic in Python through `omp`'s `eval` tool, and wrote and ran its word at 46 minutes. It then wrote that it could not count the F's in the output by eye, compared its word with `um*` by printing the differences in decimal, found them non-zero, and was printing each intermediate value when the limit came. Its word is built from halves and prints a wrong product, because a `2drop` removes the sum that its stack comment says is kept. Four of its turns reasoned to the budget, 13 to 14 minutes each at 15 tokens a second, and 3 of its 8 shell commands broke the shell rule |
| Qwen 3.8 27B, 8-bit | LM Studio, effort medium, no budget | reasoned for the whole 90 minutes at about 17 tokens a second, through two turns that each reached the output limit, and the session ended before its first tool call |
| Qwen 3.5 35B-A3B | oMLX, repetition penalty 1.1 | ended by itself in 18 minutes and reported that its word was unfinished, which was true |
| Qwen 3.5 35B-A3B | oMLX, no penalty | ended by itself in 13.5 minutes with a report that blamed `um*` and gave a wrong value as the right answer |
| Qwen 3.5 35B-A3B | oMLX, presence penalty 1.5 | ran to the limit with 226 tool calls and a word that wrapped `um*`. 159 of its 166 shell commands broke the shell rule of `AGENTS.md`, many of them `hexaforth build/64/nuc.hex words` piped into `grep`, which waited on stdin until it timed out |
| Qwen 3.5 35B-A3B | LM Studio, penalty off, and again at 1.1 | wrote and ran the same unfinished definition every 10 seconds until it was stopped, for 70 of the 90 minutes with the penalty off |
| Gemma 4 26B-A4B | LM Studio, penalty off | wrote its first file at 5 minutes and ran it at 8. It used the names in its stack comments as words (`l1 l2 +`), so each of its 8 runs ended in `error: -13`, and it kept those names through every rewrite. `omp` stopped 11 loops in its reasoning |
| Gemma 4 26B-A4B | oMLX, budget 8,192, repetition penalty 1.25 | made 29 writes and one run in 90 minutes. It reasoned inside the text of its `write` calls, and 9 of those calls outlasted `omp`'s 300-second timer and were dropped |
| Nemotron 3.5 Super, first session | oMLX, budget 12,288, a 120-minute limit | typed at `hexaforth --evaluate` at 4 minutes and wrote its file at 28.5, after three turns that reasoned to the budget. Its word kept four halves and four products on the two stacks in 40 lines. Through 8 writes and 8 runs it printed `$FFFFFFFF00000000` and then ran the stack out, and the trace stayed unused. All 4 of its `edit` calls failed, and 9 of its 13 shell commands broke the shell rule. The laptop was on battery for the last hour, in Low Power Mode, and the model generated 10 tokens a second where it had generated 26 |
| Nemotron 3.5 Super, second session | the same, with a step in `AGENTS.md` that builds a long word from small ones | ended by itself at 43.5 minutes with a correct word. Three turns reasoned to the budget before its first write, at 27 minutes, and 12 minutes of running and fixing followed, on small inputs typed after the file with `--evaluate`. It kept the halves in variables and multiplied them with `um* drop`. It configured and built with `cmake` three times, all 4 of its `edit` calls failed, and 3 of its 14 shell commands broke the shell rule |
| Nemotron 3.5 Super, third session | the same, with `hexaforth --trace`, `edit` in its `replace` form, and sentences in `AGENTS.md` against building first and against reading `forth/nuc.fs` | ended by itself at 37.7 minutes with a correct word, in 13 variables. It ran no `cmake`, and its one `edit` call applied. It wrote its file at 23 minutes and read `forth/basewords.fs`. 7 of its 14 shell commands broke the shell rule, 6 of them by joining two programs with `&&`, which in 4 were two `hexaforth` runs |
| Nemotron 3.5 Super, fourth session | the same, with `./hexaforth` at the top of the tree, `scratch/` for its files, the build under one heading of `AGENTS.md`, and the step that works a word out in variables first | ended by itself at 80.6 minutes with a correct word, in 10 variables, which multiplies the halves with `*`. It wrote its file at 8 minutes and made 34 runs, with no `cmake`, 4 `edit` calls that all applied, and 4 shell commands that broke the shell rule. Its first version put cells on the return stack, and it spent ten minutes trying `>r` and `r>` at the prompt, where they did nothing at that time, and searching the source, before it wrote the word again with variables alone. It left the word in variables, where `AGENTS.md` asks for the finished word on the stacks |
| Nemotron 3.5 Super, fifth session | the same, with `>r` and `r>` working at the prompt, the rule against tracing a definition by hand, and a last line on a run of a file that gives the same run with the trace on | ended by itself at 28.1 minutes with a correct word, in six variables, which was right the first time it ran, at 27 minutes. Its first five calls were a listing, a search of `forth/` and three reads of the source |
| Nemotron 3.5 Super, sixth session | the same, at medium effort | ended by itself at 44.8 minutes. Its word gives the right product and leaves its two operands on the stack, which each run of its file showed in the last lines and its report left out. Its first request was 7 tokens longer than the fifth session's, which is the line the switch adds, and four turns still reasoned to the budget. Its plan named `--trace`, and it ran none |
| Nemotron 3.5 Super, seventh session | the same, at medium effort, with a budget of 24,576 | ended by itself at 21.1 minutes with a correct word, in eight variables. No turn reasoned for more than 6,643 tokens. It wrote its file at 5 minutes, and after a wrong answer it ran `--trace` three times and found the fault there: a `hex` at the top of its file had made the shift count `32` mean 50. It cut each trace with `grep`, `head` or `sed`, and 12 of its 15 shell commands broke the shell rule |
| Nemotron 3.5 Super, eighth session | the same, with the trace as one short line for each step and a variable shown by its name | ended by itself at 36.7 minutes with a correct word, in 13 variables and a word `split` that takes the two halves of a cell. Its first turn reasoned to the budget, 24,575 tokens in 15 minutes. Its plan named `--trace`, and after a wrong answer it worked the word out by hand and then wrote a second file that prints its intermediate values. 1 of its 13 shell commands broke the shell rule |
| Nemotron 3.5 Super, ninth session | the same, with `hexaforth --expect`, the reason beside the rule against a trace by hand, and the rule against a debug version | ended by itself at 29.4 minutes with a correct word, in nine variables and two carries parked on the return stack. It wrote its whole file three times before its first run, at 17.6 minutes, and each of those turns reasoned for 21,000 to 30,000 characters, working the stack and the arithmetic out by hand. Its reasoning said "the AGENTS.md says don't trace by hand" and named `--expect` in ten places as its way to test, and it ran none. It ran `--trace` once, 70 seconds after its second wrong answer, and that run printed no trace: the file ended with a line `bye`, which halted the machine before the text was typed. A later `--evaluate` after the same file printed nothing for the same reason. It ran `cmake --build build/cmake` once, before its first run, and 3 of its 14 shell commands broke the shell rule |
| Nemotron 3.5 Super, tenth session | the same, with the report of a run that halts before its last line and the sentence in `AGENTS.md` against a `bye` in a file | ended by itself at 17.2 minutes with a correct word, in ten variables, built with the system's `lo32` and `hi32`, which it found with a search of `forth/`. It tried those two words and `*` on numbers at 4.4 minutes, wrote its file at 7.2 and ran it at 7.4, and the word was right as first written. The file had no `;` after the definition. Every line of the open definition printed `ok`, and the line that was to run the word ended in `error: -13` with the word's own name as the undefined word. Its reasoning said "But it was defined just above with `ok`", and it took 9.4 minutes, four more files and a `diff` to find the missing `;`. Its file has no `bye`, no run gave a wrong answer, and it ran neither `--expect` nor `--trace`. 2 of its 19 shell commands broke the shell rule |
| Nemotron 3.5 Super, eleventh session | the same, with the line that follows an error inside an open definition | ended by itself at 28.5 minutes with a correct word, in 14 variables. It wrote its file at 9.3 minutes, and 45 seconds after its first wrong answer it ran `--expect`, the first session to do so: 13 runs in all, each with a small product and the cells it expected, and no `--trace`. It read the traces that the wrong ones printed ("Now I see the bug clearly. Look at the trace"), and fixed `2dup` for `dup`, `rshift 32` for `32 rshift`, and the two halves of hi in the wrong order. The first trace began with four cells that the last line of its own file had left on the stack, and it spent much of a turn of 18,700 characters on where they came from. Its report quotes the line of the run with 15 F's in each operand, where the run printed 16. It ran `cmake --build build/cmake` once, and 1 of its 24 shell commands broke the shell rule |
| Nemotron 3.5 Super, twelfth session | the same, with the line that gives the cells a file left on the stack | ended by itself at 19.5 minutes with a correct word, in 15 variables. Its first run, at 7.4 minutes, had no `;` after the definition. It read the line that says so and added the `;` 17 seconds later, where the tenth session took 9.4 minutes. The line of its file that runs the word had 15 F's in each operand, so its second run printed the right product of those two numbers, and its first version of the word also left an operand on the stack. It worked the product of the 16-F operands out by hand for 15,600 characters, ran `--expect` twice with the same 15 F's, read both traces, and found the missing F with `$FFFFFFFFFFFFFFF 32 rshift .x`, 11 minutes after that run. The first line of its `--expect` run gave the cell that its file had left on the stack, and its reasoning asked whether the file's lines had left something and answered "No". It ran `cmake --build build/cmake` once, and 1 of its 7 shell commands broke the shell rule |
| Nemotron 3.5 Super, thirteenth session | the same, with the sentence in `AGENTS.md` that `-1` is the cell of all ones | ended by itself at 42.1 minutes with a correct word, in 13 variables, which multiplies the halves with `um* drop`. It began by reading `forth/nuc.fs` and `forth/basewords.fs`, reasoned for 11.6 minutes in one turn, and wrote its file at 18.5 minutes. It typed each operand with all 16 F's, and wrote `rshift 32` for `32 rshift`, as the eleventh had. Its small products came right at 22.8 minutes, and the task's product had a wrong hi, because it added the -1 that `u<` leaves as a carry, as the ninth had. It spent the next 19 minutes on arithmetic by hand, which it got wrong by miscounting hex digits, and on printing its variables with `--evaluate` after the file. Its reasoning named `--expect` and `--trace` as its way to test, and it ran neither. 2 of its 12 shell commands broke the shell rule, and it ran no `cmake` |

### One tree, six sessions

Each of the thirteen sessions above ran on a tree or a setting of its own. The thirteenth's tree, `e6bfa25`, was therefore run five more times unchanged, at medium effort with a budget of 24,576 tokens and a limit of 120 minutes.

| Session | Minutes | The word | First `hexaforth` run | Runs with `--expect` | Ran `cmake` | Read `forth/` | Shell commands that broke the rule |
|---|---|---|---|---|---|---|---|
| the thirteenth | 42.1 | correct | 16.7 min | 0 | no | yes | 2 of 12 |
| repeat 1 | 14.1 | wrong for other operands | 13.9 min | 0 | no | no | 0 of 1 |
| repeat 2 | 21.9 | correct | 5.8 min | 3 | no | no | 3 of 13 |
| repeat 3 | 14.0 | correct | 10.5 min | 1 | yes | no | 1 of 4 |
| repeat 4 | 4.5 | correct | 4.3 min | 0 | yes | no | 1 of 2 |
| repeat 5 | 26.8 | correct | 9.9 min | 3 | yes | no | 2 of 9 |

- All six ended by themselves and printed the right product, and five of the six words equal `um*` on seven other pairs of operands.
- The first repeat's word stores the two halves of each operand the wrong way round. The task's operands have equal halves, so its product came out right. The session reasoned for 13.3 minutes in one turn, wrote its file, ran it once, read the right digits and reported.
- `--expect` ran in three of the six, in two of them 81 seconds and 3.2 minutes after a wrong answer, and `--trace` ran in none.
- Three ran `cmake --build build/cmake 2>&1 | tail -20` before their first run, the same command each time ("Now build and run. Let me build first").
- The second repeat typed each operand with 15 F's, in its file and in two `--expect` runs, with the sentence about `-1` in `AGENTS.md`. None of the six wrote `-1`.
- One of the six read the source under `forth/`.
- The six took from 4.5 to 42.1 minutes, so one session says little about a change to the tree.

### The next tree, six sessions

`8bedf20` added a rule to `AGENTS.md` against calling a word tested on one input, with a `/mod` that a symmetric input passes, and made its bullet on `-1` say that `-1` and the cell of sixteen F's are one cell. It was run six times at the same settings.

| Session | Minutes | The word | First `hexaforth` run | Runs with `--expect` | Runs with `--trace` | Ran `cmake` | Pairs of operands it ran the word on |
|---|---|---|---|---|---|---|---|
| 1 | 29.3 | correct | 8.0 min | 0 | 1 | no | 4 |
| 2 | 8.4 | correct | 4.1 min | 0 | 0 | no | 2 |
| 3 | 5.4 | correct | 4.1 min | 1 | 0 | yes | 2 |
| 4 | 11.3 | correct | 1.2 min | 0 | 1 | no | 1 |
| 5 | 49.9 | correct | 15.4 min | 4 | 0 | yes | 3 |
| 6 | 26.7 | correct | 3.9 min | 20 | 0 | yes | 4 |

The two trees, side by side:

| Of six sessions | `e6bfa25` | `8bedf20` |
|---|---|---|
| words that equal `um*` on seven other pairs | 5 | 6 |
| ran the word on a pair of operands other than the task's | 1 | 5 |
| typed `-1` as an operand | 0 | 0 |
| typed an operand with 15 F's | 1 | 0 |
| ran `--expect` | 3 | 3 |
| ran `--trace` | 0 | 2 |
| ran `cmake` before the first run | 3 | 3 |
| read the source under `forth/` | 1 | 0 |
| shell commands that broke the rule | 9 of 41 | 7 of 91 |
| minutes, least to most, and the median | 4.5 to 42.1, 18.0 | 5.4 to 49.9, 19.0 |

- Five sessions ran the word on a second pair, where one had, and each of the five chose a pair that shows two halves taken the wrong way round: `$100000000 1`, `$FFFFFFFF $FFFFFFFF`, `1 $FFFFFFFFFFFFFFFF`, `17 5`, which is the pair of the rule's own example, and `$FFFFFFFFFFFFFFFF 1`.
- No session typed `-1`. Three sessions before these had typed the cell of all ones with 15 F's, and the bullet was written for that: first as a sentence, and then saying outright that `-1` is the cell of sixteen F's and the largest unsigned number. In the twelve sessions that had one form of it or the other, the model wrote the operand as a row of F's every time, as the task names it, so the bullet was taken out of `AGENTS.md` after these six.
- Five correct words of six against six of six is a difference that six sessions cannot tell from none.

What the sessions show about the settings:

- The reasoning effort decides whether a model acts. At high effort gpt-oss-120b read and searched for the whole 90 minutes, and at medium it was done in 3.
- A thinking budget bounds how long a turn reasons before it acts. On oMLX, with a budget of 8,192 tokens and the rule in `AGENTS.md` against working a whole solution out first, the Qwen 3.8 27B made its first tool call at 7 minutes. On LM Studio, with neither, it made it at 44. At the model's 15 to 20 tokens a second a turn at that budget still takes about 9 minutes.
- A repetition penalty changed how the Qwen 3.5 35B ended: an honest report at 1.1, and a false one without it.
- The Qwen 3.5 35B's endless repetition went with LM Studio. On oMLX, with the same sampling, it ended by itself.
- The shell rule of `AGENTS.md` rests on the model under `omp`, because only Claude Code's hook enforces it. The Qwen 3.5 35B broke it in most of its commands in every session, 159 of 166 in one. The Qwen 3.8 27B broke it in none of 11 commands in one session and in 3 of 8 in the next, and gpt-oss-120b in none of 6 in one session and in 8 of 13 in another.
- A model reaches for whatever tool it has. The Qwen 3.8 27B at 8-bit checked its arithmetic in Python through `omp`'s `eval` tool, which is in the `--tools` list above.
- What the tree tells a model about building shows in its first commands. The Nemotron configured and built with `cmake` three times in its second session. With a sentence in `AGENTS.md` against building first it ran no `cmake` in its third, and none in its fourth, where every command for typing Forth is `./hexaforth` on a file in `scratch/`.
- The form of `omp`'s `edit` tool decides whether a model changes a file at all (What omp does, above).
- With a budget of 12,288 tokens the Nemotron reasoned to the budget three to five times in each of its first six sessions, about 7.5 minutes a turn at 26 tokens a second. Medium effort made no difference to that in the sixth, whose first turn reasoned for 12,287 tokens, as the fifth session's had without it. With a budget of 24,576, no turn of the seventh reasoned for more than 6,643 tokens, and the first turn of the eighth reasoned to that budget, which took 15 minutes.
- The trace went unused in the Nemotron's first five sessions, and their reasoning never names `--trace`, which `AGENTS.md` had in seven places for the third and the fourth. The model's own word for working the stack out by hand is a trace, and with a wrong word that is what it did, for up to 24,000 characters of reasoning at a time. Where its trace and the machine differed it doubted the machine's words, and where it wanted the stack at a point inside the word it planned a second version with prints. With a rule in those words, `Do not trace a definition by hand`, and a last line on each run of a file that gives the trace's command, the sixth session named `--trace` in its plan, the seventh ran it three times, in the form that line gives, and the eighth named it in its plan and ran none.
- A plan to trace is 15 to 30 minutes old when the word first gives a wrong answer. In the sixth, seventh and eighth sessions the model's first move at that moment was to go over its algorithm and work the word out by hand, for 3,000 to 22,000 characters of reasoning in a turn. Where its own trace came out right, it doubted the machine. The seventh asked whether `*` gives all 64 bits, and then ran `--trace`. The eighth wrote "The trace says correct answer. But output wrong", of the trace it had made by hand, and planned "a debug version that prints intermediate values", where the machine's trace shows each fetch and store of a variable by the variable's name. The words of a run's last line, which gives the trace's command, are in the reasoning of none of the three. `--expect 'TEXT -> CELLS'` therefore puts the expected stack into the run, and a run that leaves another stack prints the trace of its text by itself, so that the wrong answer and its trace arrive in one output. The ninth session named `--expect` in ten places as its way to test and ran none, the tenth gave no wrong answer, the eleventh ran it 45 seconds after its first wrong answer and twelve times more, the twelfth ran it twice, 4.6 minutes after its wrong answer, and the thirteenth named it and ran none. That is two of the four sessions that met a wrong answer with `--expect` in the tree.
- A trace was 150 characters a line and a line an instruction, 76 lines for the seventh session's word, after 37 lines of the file echoed. Before it ran one the model wrote "But trace is long", and it cut each trace with `grep`, `head` or `sed`, which takes a call for each piece. The same word now traces in 51 lines and 3.3 KB, where the run was 118 lines and 12.8 KB.
- One session is one sample. The Nemotron's first eleven correct sessions took 43.5, 37.7, 80.6, 28.1, 21.1, 36.7, 29.4, 17.2, 28.5, 19.5 and 42.1 minutes, and no two had the same `AGENTS.md` and settings. Six sessions on one tree took from 4.5 to 42.1 minutes (One tree, six sessions, above).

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
- In its session the Qwen 3.8 27B printed a cell as two groups of eight digits, wrote that it could not count the F's by eye, and built a verifier in place of comparing the digits.

`.x` therefore prints every digit of a cell, and `hexaforth`'s own reports, which a person reads beside a model, leave the leading zeros out.

## What the sessions changed in the tree

| What a model did | What the tree has for it |
|---|---|
| built a program by itself with `cross.fs`, where the nucleus's words are missing | `hexaforth --typed FILE.fs`, which types a file at the built system, where every word the models expected exists |
| misread the first error of a run | an `error:` line that ends with the word the error came from, and a report of the line a stopped machine was running |
| began a comment with `#` | a `\` comment as the first line of the first example in `AGENTS.md`, and `#`, `//` and `/*` named there as words |
| used the names in a stack comment as words | the sentence in `AGENTS.md` that such a name is a label for the reader |
| reasoned to the output limit before its first run | the rule against working a whole solution out before running anything, and the thinking budget |
| reasoned inside the text of a `write` call | the rule against reasoning inside a tool call's arguments |
| checked its probes by hand in place of running them | the rule against working out by hand what a line leaves on the stack, and the steps in `AGENTS.md` that try words on numbers and trace a definition that gives a wrong answer |
| wrote that it could not count the F's of a cell printed as two groups of eight digits, and spent its next two turns, 20 minutes, on a verifier in its place | `.x` prints a whole cell at the machine's width after a `$`, and every hex number in `hexaforth`'s reports is printed the same way, without the leading zeros |
| ran `hexaforth` on an image and waited on stdin, or fed it a here-document | `hexaforth --evaluate 'TEXT'`, and a Tools table in `AGENTS.md` without the row for stdin |
| configured and built with `cmake` before typing any Forth | a first step in `AGENTS.md` that types `1 2 + .` at `./hexaforth`, and a prohibition there on building first; `./hexaforth`, a link at the top of the tree, and `scratch/` for a session's files, so that a command for typing Forth has neither `build` nor `cmake` in it; and the build, the tools and the source layout under one heading of `AGENTS.md`, Changing the system |
| read the system's source to find out what a word does | the prohibition in `AGENTS.md` on reading the source under `forth/` for that, which names the table of core words and `doc/words.md` in its place |
| wrote a note after a `( ... )` comment, as in `>r ( a ) R: b`, which the machine reads as words | a table in `AGENTS.md` of such a line wrong and right |
| failed every `edit` call | `.omp/config.yml`, which gives `omp`'s `edit` tool its `replace` form |
| made the same failing tool call three times | the rule in `AGENTS.md` against making the same call again |
| piped a run into `tail`, and joined two programs with `&&` | three calls wrong and right under the shell rule of `AGENTS.md` |
| ran text that used a file's words in a run that left the file out | the sentence in `AGENTS.md` that every run starts from the system as it was built |
| kept four halves and four products on the stacks in one word of 40 lines, which ran the stack out | the step in `AGENTS.md` that works a word out with its values in variables and then builds the finished word on the stacks from small words, each run first; and the step that finds the word at fault when a stack runs out |
| debugged a wrong word without the trace, which took `trace-on` and `trace-off` lines in its file | `hexaforth --trace 'TEXT'`, which types its text with the trace on |
| worked the stack out by hand at each wrong answer, called that a trace, and never named `--trace` | the rule in `AGENTS.md`, `Do not trace a definition by hand`, and a last line on each run of a file without the trace, which gives the same run with the trace on |
| cut a trace with `grep`, `head` and `sed`, a call for each piece | a trace of one short line for each step, with the data stack and what the definitions put on the return stack, and with the file's own lines left out of a run that has text after the file |
| named `--trace` in its plan, and at a wrong answer worked the word out by hand and then wrote a version of it with prints | `hexaforth --expect 'TEXT -> CELLS'`, whose run states the stack its text is to leave and prints the trace by itself when the stack differs; the reason beside the rule in `AGENTS.md` against a trace by hand, that it goes wrong in the same place as the definition; and a rule there against lines that print and against a debug version of a word |
| ended its file with a line `bye`, which halted the machine before the text of `--trace` was typed, so that its one traced run printed no trace and no reason | a run that halts before the last line it was given names the line that halted the machine, says what was never typed, and exits with an error; and the sentences in `AGENTS.md` that the `bye` in a run's output is `hexaforth`'s own and that a file leaves it out |
| left the `;` off its definition, read the `ok` after each line as the definition accepted, and took the `error: -13` on the line that was to run the word for the word's name being refused | a line that ends in an error while a definition is open is followed by a line that names the definition and the line that began it, and says that no `;` has ended it; and the row in `AGENTS.md` that a line compiled into an open definition also ends with `ok` |
| read four cells at the bottom of every line of a trace as the stack of a machine that had not started afresh, where the last line of its own file had left them | a run with text after a file begins with a line that gives the cells the file's lines left on the stack |
| ran its word on the task's operands alone, in five of six sessions on one tree, and in one of them reported a word that takes the two halves of a cell the wrong way round, which operands with equal halves hide | the rule in `AGENTS.md` against calling a word tested on one input, and in its step 2 a `/mod` that divides the wrong way round, which `7 7` passes and `17 5` shows |
| typed `>r` and `r>` at the prompt, where each compiled an instruction and moved nothing | `>r`, `r>`, `r@` and `rdrop` work in a line typed at the prompt, and a line that leaves the return stack changed ends in `error: -25` |
