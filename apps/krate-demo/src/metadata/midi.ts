// The snapshot's `midi` member from what the running plugin listens to (specs/krate-demo-phase25/plan.md sections 3.13
// and 4.4; FR-041). Pure.

import type { ControllerType, PluginMidi } from '../host/index.ts';
import type { SnapshotMidi } from './types.ts';

const TYPE_ORDER: Readonly<Record<ControllerType, number>> = { pitchBend: 0, controlChange: 1, channelPressure: 2 };

/** One group per `keyOf` with its channels ascending, the groups by their first channel. */
function byGroup<T extends { readonly channel: number }>(
  entries: readonly T[], keyOf: (entry: T) => string,
): { readonly entry: T; readonly channels: readonly number[] }[] {
  const groups = new Map<string, { readonly entry: T; readonly channels: number[] }>();
  for (const entry of [...entries].sort((a, b) => a.channel - b.channel)) {
    const key = keyOf(entry);
    const group = groups.get(key);
    if (group === undefined) groups.set(key, { entry, channels: [entry.channel] });
    else group.channels.push(entry.channel);
  }
  return [...groups.values()];
}

/**
 * Groups by type, controller and ParamID and numbers the targets from 1. `titleOf` and `semanticIdOf` are keyed by
 * ParamID; no ParamID reaches the result.
 */
export function snapshotMidi(
  midi: PluginMidi, titleOf: ReadonlyMap<number, string>, semanticIdOf: ReadonlyMap<number, string>,
): SnapshotMidi {
  const parameterId = (id: number): { readonly parameterId?: string } => {
    const semanticId = semanticIdOf.get(id);
    return semanticId === undefined ? {} : { parameterId: semanticId };
  };
  // The sort is stable, so the groups of one type and controller stay in the order of their first channel.
  const controllers = byGroup(midi.controllers, (c) => `${c.kind} ${String(c.controller)} ${String(c.id)}`)
    .sort(({ entry: a }, { entry: b }) =>
      TYPE_ORDER[a.kind] - TYPE_ORDER[b.kind] || (a.controller ?? 0) - (b.controller ?? 0));
  const targets = new Map<number, number>();
  return {
    controllers: controllers.map(({ entry, channels }) => {
      const target = targets.get(entry.id) ?? targets.size + 1;
      targets.set(entry.id, target);
      const title = titleOf.get(entry.id) ?? '';
      return {
        type: entry.kind,
        ...(entry.controller === undefined ? {} : { controller: entry.controller }),
        name: title === '' ? entry.kind : title,
        channels,
        default: entry.default,
        target,
        ...parameterId(entry.id),
      };
    }),
    programs: byGroup(midi.programs, (p) => String(p.id))
      .map(({ entry, channels }) => ({ channels, count: entry.count, ...parameterId(entry.id) })),
  };
}
