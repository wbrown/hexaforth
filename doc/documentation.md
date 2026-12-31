# Writing documentation and comments

`doc/documentation.md` defines the prose, layout, table and comment standards for Markdown documents, source comments, test messages and reports in this repository. Forth source layout and stack comments also follow `doc/formatting.md`.

## Sentences

Every sentence in a document, comment, test failure message or report follows twelve plain-language rules:

1. **Subject and finite verb:** Every sentence has a subject and a finite verb on the first pass. An imperative starts with its verb and does not have a subject. Do not write a noun phrase with a full stop after it.
2. **Subject first:** Put the subject first, then the verb, then the rest. Do not place a conditional, temporal or prepositional clause before the subject.
3. **One statement per sentence:** Write one statement in each sentence. Do not join independent clauses with a comma, a semicolon, a colon chain, or a comma and a conjunction (`, and`, `, so`, `, because`). Split joined clauses into separate sentences or into a bullet list.
4. **No participial tails or comma appositives:** Do not append `, <verb>ing ...` to the end of a sentence. Do not set an appositive noun phrase off between two commas.
5. **No nested clauses:** Split a clause inside another clause into two sentences.
6. **At most one possessive:** Do not stack two possessives in one noun phrase. Rewrite `X's Y's Z` as `the Z of X's Y`.
7. **Negation on the verb:** Put `not` on the verb (`does not have`, `did not run`, `do not shift`), or put `no` directly before a subject noun. Do not put `no` or `nothing` on an object after a verb (`has no`, `gives X no Y`, `says nothing of`). Do not frame a claim as `not X, but Y`.
8. **Plain verbs:** Use `has`, `is`, `is in`, `says` and `lists` for possession, identity, place and text. Do not substitute forms of `carry`, `hold`, `stand`, `read` (for what text says), `put`, `set`, `sit`, `seat`, `spend`, `wear` or `lie`.
9. **Active voice:** Make the actor the subject of the verb.
10. **Plain words and consistent names:** Define each technical term at or before its first use and spell that term one way throughout. Do not coin compound nouns or compound adjectives for a session. State the plain fact in ordinary words.
11. **One referent per pronoun:** Do not write `it`, `its`, `they`, `them` or `their` after two or more candidate nouns of the same number in the same sentence. Repeat the noun instead.
12. **Unbroken subject and verb:** Do not put parentheses or dashes between the opening noun phrase and its finite verb. Do not use em-dashes (`—`) as clause punctuation.

| Rule | Wrong | Right |
|---|---|---|
| Subject and finite verb | `The CPU's counted registers.` | `Yosys maps the CPU's registers to flip-flops.` |
| Subject first | `When an instruction reads memory, the CPU waits one cycle.` | `The CPU waits one cycle when an instruction reads memory.` |
| One statement | `The ROM is in page 0, and the display is in main memory.` | `The ROM is in page 0. The display is in main memory.` |
| No participial tail | `The kernel, a ROM on page 0, boots the disk, loading block 0.` | `The kernel is a ROM on page 0. It boots the disk and loads block 0.` |
| No nested clause | `A call that targets a page that is outside page 0 uses execute.` | `A call can target a page outside page 0. That call uses execute.` |
| One possessive | `the image's dictionary's chains` | `the chains of the image's dictionary` |
| Negation on the verb | `The kernel holds no drawing code.` | `The kernel does not have drawing code.` |
| Plain verbs | `The header carries the execution token.` | `The header has the execution token.` |
| Active voice | `Every output pixel is compared by bench_check.` | `bench_check compares every output pixel.` |
| One referent | `The harness loads the image into RAM and checks its size.` | `The harness loads the image into RAM and checks the image's size.` |
| Unbroken subject | `The upper half of page 0 (outside the ROM) has nucleus words.` | `The upper half of page 0 is outside the ROM and has nucleus words.` |

## Documents and layout

- **One topic per unit:** Keep each paragraph to one subject. Replace a semicolon chain or a dense list of parallel facts with a bullet list that states one fact per bullet.
- **Soft-wrapped Markdown:** Write each paragraph and each bullet on a single line without a manual newline mid-sentence. Commit messages wrap at 72 columns. Forth blocks follow `doc/formatting.md`.
- **Single source of truth:** State each encoding, layout, size or figure in one home and point to that home from elsewhere. `README.md` is the one document that states benchmark, gate-count and code-size figures. `README.md` pairs each figure with the CMake target that prints and checks that figure (`CLAUDE.md`, target `figures`).
- **Separate specifications, plans and workflow rules:** A specification (`MODEL.md`) states what the machine or system is in the present tense, without steps, dates, status notes or author rulings. A plan (`doc/boot.md`) states ordered work and which parts exist, without session logs or dates. Process and workflow rules belong in `CLAUDE.md`, `AGENTS.md`, `doc/formatting.md` and `doc/documentation.md`.
- **No transient state or revision history:** Do not write `Last Updated` headers, version rosters, working-tree or push status (`uncommitted`, `not yet pushed`), test pass tallies, or revision narrative (`now excludes`, `used to`, `when this was written`) into documents. Git records history and working-tree state. The test suite records test runs.
- **Evidence for verification claims:** State that code builds, passes or measures a figure only when the target or tool ran and checked the output. Name the narrowest target or test that falsifies the claim.
- **Delete spans that do not add a fact:** Cut filler connectives (`worth noting`), idle intensifiers (`genuinely`), restatement clauses, clefts (`what X decides is Y`), and self-undermining caveats (`this may be incomplete`).

## Tables

- **Name every column and unit:** Give every column a header under twenty characters. The first column gets a header too. Name the unit in every numeric column header (`Gates`, `64-bit (M clocks)`, `Code (bytes)`). Keep numeric cells to bare numbers. State shared conditions in the lead sentence above the table. Write the unit beside any number in running prose.
- **Label pass or failure counts:** A table of test or check results counts passes or counts failures and states which one in its column header.

## Comments

- **Describe the present file:** A comment states a present fact about the file beyond what the code already says. Restate a stale comment in the present tense. Deleting the comment drops a fact that the next reader needs.
- **No diff-reader narration:** Do not mention prior code (`no longer`, `previously`, `used to`, `was renamed`), counterfactual history (`would have broken`), commit hashes, before-and-after measurements, ticket or PR numbers, or scratch self-corrections. History and measurements belong in commit messages and `doc/superoptimizations.md`.
- **Verify call shapes as well as outcomes:** A comment can name a function or Forth word. Confirm that the code calls that function or word. A refactor that replaces two calls with one named function leaves outcome descriptions true and call-shape comments false.
- **Stop after the fact:** Cut restatements in other words, analogies, and walks through rejected alternatives. A multi-consequence invariant gets one short sentence per consequence.
- **Apply the contrast test to `rather than`, `instead of` and `unlike`:** Keep a contrast that names a prohibited behaviour (an invariant) or an external constraint outside the file. Cut any contrast that defends an implementation choice against another design in the same file. Cut the contrast clause whenever the sentence already states the consequence (`updates the cell in place so readers see one write`).
- **Cite files and symbols, never line numbers:** Refer to a file path and a function, word or constant name (`vm.c`, `bench/check.c`). Line numbers drift on the next edit above them. The target `said` checks that every file name mentioned in comments and documents exists in the tree.

## Reports, commit messages and reviews

- **Plain English and factual voice:** Name things by what they are before using internal labels. State what changed, why, what failed, and any decision the user owns. Leave out editorializing, deferral or ranking labels (`nit`, `minor`, `pre-existing`, `non-blocking`), and bookkeeping tallies (`N of M`, lists of files read).
- **Full paths and contiguous excerpts:** Write file paths in full without `...` elisions. Quote tool output and code in contiguous verbatim blocks. Do not write a bare `#2` for an item number in commit messages or pull requests. Write `item 2` so GitHub does not link an unrelated issue.
