// The frame pairs of the Krate Demo Phase 16 acceptance run, judgement.md and the verdict (specs/krate-demo-phase16
// plan.md section 3.12, "The frame pair" and "judgement.md"; spec FR-017, SC-015). Exports only, no CLI; acceptance.mjs
// re-exports them. Pure: no file access and no process.
import { AFTER_MS, LEAD_MS, TAIL_MS } from './trial-rules.mjs';

const ACCEPTANCE = 'specs/krate-demo-phase16/evidence/acceptance.mjs';

/** The application's own tolerance between two times (apps/krate-demo/src/capture/verify.ts, TIME_EPSILON_MS). */
const EPSILON_MS = 1e-6;

// ---- the frame pair -----------------------------------------------------------------------------------------------------

/**
 * The frames of one visible change: the last one before its start minus one frame period, and the first one at or after
 * AFTER_MS after its end. `log` is the segment's execution log, `change` an entry of visibleChanges, `frameTimesMs` the
 * recording's own timestamps. { beforeIndex, beforeMs, afterIndex, afterMs }, or { problem } where the recording has none.
 */
export function framePair(log, change, frameTimesMs) {
  const { capture } = log;
  const preRollOffsetMs = capture?.latency?.preRollOffsetMs;
  if (preRollOffsetMs === undefined) return { problem: 'the execution log has no capture record with a latency' };
  const sample = log.actions.find((a) => a.path === change.actionPath)?.started?.absoluteSample ?? null;
  if (sample === null) return { problem: `${change.actionPath}: the execution log has no start sample` };

  const startMs = (sample * 1000) / capture.host.sampleRate + preRollOffsetMs;
  const endMs = startMs + (change.endMs - change.startMs);
  const problem = (text) => ({ problem: `${change.actionPath}: ${text}` });

  // The pre-roll offset aligns only to one frame, so a frame stamped just before the change can already show the new value
  // (apps/krate-demo/src/capture/verify.ts, measureUiChanges).
  const beforeLimit = startMs - 1000 / capture.configuration.frameRate;
  const beforeIndex = frameTimesMs.findLastIndex((t) => t <= beforeLimit - EPSILON_MS);
  if (beforeIndex < 0) return problem(`no frame before the change at ${startMs.toFixed(3)} ms`);
  const beforeMs = frameTimesMs[beforeIndex];
  if (startMs - beforeMs > LEAD_MS + EPSILON_MS) {
    return problem(`frame ${beforeIndex} is ${(startMs - beforeMs).toFixed(3)} ms before the change, at most ${LEAD_MS} ms`);
  }

  const afterIndex = frameTimesMs.findIndex((t) => t >= endMs + AFTER_MS - EPSILON_MS);
  if (afterIndex < 0) return problem(`no frame ${AFTER_MS} ms after the change's end at ${endMs.toFixed(3)} ms`);
  const afterMs = frameTimesMs[afterIndex];
  if (afterMs - endMs > AFTER_MS + TAIL_MS + EPSILON_MS) {
    return problem(`frame ${afterIndex} is ${(afterMs - endMs).toFixed(3)} ms after the change's end, `
      + `at most ${AFTER_MS + TAIL_MS} ms`);
  }
  return { beforeIndex, beforeMs, afterIndex, afterMs };
}

// ---- judgement.md -------------------------------------------------------------------------------------------------------

/** SC-015's two questions. */
const QUESTIONS = [
  'Does the control for this parameter show another value in the second frame?',
  'Is the editor free of any other window?',
];
const FIRST = 'First frame';
const SECOND = 'Second frame';

const frameLine = (label, f) => `- ${label}: \`${f.file}\`, SHA-256 \`${f.sha256}\`, frame ${f.index} at ${f.ms} ms, value ${f.value}`;

/** `pairs` are the `frames` of result.json: [{ parameterId, segmentId, before, after }], each frame { file, sha256, index, ms, value }. */
export function judgementMarkdown(pairs) {
  return [
    '# Lane A16: frame judgement (SC-015)',
    '',
    'Look at both frames of each pair and write yes or no behind each "Answer:". Anything else counts as open. Then run',
    `\`node ${ACCEPTANCE} <data file> --judge\`. The lane passes only when every answer is yes.`,
    '',
    ...pairs.flatMap((p, i) => [
      `## Pair ${i + 1} of ${pairs.length}: \`${p.parameterId}\` in segment \`${p.segmentId}\``,
      '',
      frameLine(FIRST, p.before),
      frameLine(SECOND, p.after),
      '',
      ...QUESTIONS.flatMap((q) => [q, '', 'Answer:', '']),
    ]),
  ].join('\n');
}

const SECTION = /^## Pair (\d+) of (\d+): `([^`]+)` in segment `([^`]+)`$/;

function parseSection(name, lines) {
  const hashOf = (label) => {
    const hash = lines.find((l) => l.startsWith(`- ${label}: `))?.match(/SHA-256 `([0-9a-f]{64})`/)?.[1];
    if (hash === undefined) throw new Error(`judgement.md, ${name}: no SHA-256 of the ${label.toLowerCase()}`);
    return hash;
  };
  const answers = QUESTIONS.map((question) => {
    const at = lines.indexOf(question);
    const line = at < 0 ? undefined : lines[at + 1];
    if (!line?.startsWith('Answer:')) throw new Error(`judgement.md, ${name}: no answer line for "${question}"`);
    const answer = line.slice('Answer:'.length).trim();
    return answer === 'yes' || answer === 'no' ? answer : null;
  });
  return { beforeSha256: hashOf(FIRST), afterSha256: hashOf(SECOND), answers };
}

/**
 * The sections of judgement.md: [{ parameterId, segmentId, beforeSha256, afterSha256, answers }] with one 'yes', 'no' or
 * null (open) per question. Throws when a section is unknown, missing or incomplete.
 */
export function parseJudgement(text) {
  const sections = [];
  for (const line of text.split(/\r?\n/).map((l) => l.trim()).filter((l) => l !== '')) {
    if (line.startsWith('## ')) {
      const head = line.match(SECTION);
      if (head === null) throw new Error(`judgement.md: unknown section "${line}"`);
      sections.push({ head, lines: [] });
    } else {
      sections.at(-1)?.lines.push(line);
    }
  }
  if (sections.length === 0) throw new Error('judgement.md has no section');
  return sections.map(({ head: [, number, count, parameterId, segmentId], lines }, i) => {
    if (Number(number) !== i + 1 || Number(count) !== sections.length) {
      throw new Error(`judgement.md: section ${i + 1} of ${sections.length} is pair ${number} of ${count}`);
    }
    return { parameterId, segmentId, ...parseSection(`pair ${number}`, lines) };
  });
}

// ---- the verdict --------------------------------------------------------------------------------------------------------

/**
 * 'failed' | 'pending-judgement' | 'passed'. `record` is result.json with its `checks` and `frames`; `judgement` is what
 * parseJudgement returned, or null before anybody looked. A "no" fails; an open answer, or one about other frames than the
 * record's, leaves the judgement pending.
 */
export function verdictOf(record, judgement) {
  const { checks, frames } = record;
  if (checks.length === 0 || checks.some((c) => c.pass !== true)) return 'failed';
  const sections = judgement ?? [];
  const sameFrames = sections.length > 0 && sections.length === frames.length && sections.every((s, i) =>
    s.parameterId === frames[i].parameterId && s.segmentId === frames[i].segmentId
    && s.beforeSha256 === frames[i].before.sha256 && s.afterSha256 === frames[i].after.sha256);
  if (!sameFrames) return 'pending-judgement';
  const answers = sections.flatMap((s) => s.answers);
  if (answers.includes('no')) return 'failed';
  return answers.every((a) => a === 'yes') ? 'passed' : 'pending-judgement';
}
