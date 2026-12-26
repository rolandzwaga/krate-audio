# Lane S17: the time runs were made twice (SC-005)

2026-12-26, HEAD `92f9248fb`. The limit is 21.3 s for the slowest shard (`../start.md`).

| Pair | Run 1 | Run 2 | Sum of all shards | Verdict |
|---|---|---|---|---|
| First, right after O17 | 26.3 s (`profundum_tests`, shard 5) | 22.6 s (`seraphis_tests`, shard 20) | 435.7 s, 406.8 s | over the limit |
| Repeat, after A17 | **19.7 s** (`seraphis_tests`, shard 20) | 20.4 s (`seraphis_tests`, shard 20) | 368.8 s, 375.4 s | within the limit |

**Why the pair was repeated:** `lanes.md` allows it when something else was running. A measurement a few minutes after the first pair showed
Windows Defender (`MsMpEng`) at 3.2 cores and the processor at 101 % of its base speed. Before the repeat, Defender was at 0.3 cores and the
processor at 155 %. The load during the first pair itself was not measured. The sum of all shards at the base was 337 s.

No code, filter, limit or `--share` changed between the pairs. `time-*.txt`, `shard-times-1/2.tsv` and `case-times-1/2.tsv` in this folder are
those of the repeat. `gate-plugins.txt`, `gate-fixture.txt` and `../vocabulary.json` are of the first round; they have no time limit.

Conformance cases in the better run (repeat, run 1): `Seraphis_PresentationConformance` 12.688 s, `Profundum_PresentationConformance`
11.603 s.
