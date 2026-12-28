// FR-041, SC-011 (generator): the snapshot's `midi` member from the host's mapping (specs/krate-demo-phase25/plan.md
// sections 3.13 and 4.4; tasks.md T018). A pure function, no host; the report's two lines are in metadata-generate.test.ts.

import { describe, expect, it } from 'vitest';

import type { ControllerType, PluginMidi } from '../../src/host/index.ts';
import type { VstParamId } from '../../src/host/types.ts';
import { snapshotMidi } from '../../src/metadata/midi.ts';

type Controller = PluginMidi['controllers'][number];
type Program = PluginMidi['programs'][number];

/** ParamIDs that no channel, default, count or target of this file equals, so a search for one finds only a leak. */
const BEND = 900001;
const MOD = 900002;
const CUTOFF = 900003;
const PRESSURE = 900004;
const PROGRAM = 900005;

const TITLES = new Map([
  [BEND, 'Pitch Bend'], [MOD, 'Mod Wheel'], [CUTOFF, 'Cutoff'], [PRESSURE, 'Channel Pressure'], [PROGRAM, 'Program'],
]);
const NO_IDS = new Map<number, string>();

function on(channels: readonly number[], kind: ControllerType, id: number, rest: number, controller?: number): Controller[] {
  return channels.map((channel) => ({
    kind, ...(controller === undefined ? {} : { controller }), channel, id: id as VstParamId, default: rest,
  }));
}

const programs = (channels: readonly number[], id: number, count: number): Program[] =>
  channels.map((channel) => ({ channel, id: id as VstParamId, count }));

describe('snapshotMidi (FR-041)', () => {
  it('one entry per type, controller and ParamID, its channels ascending; one target number per ParamID', () => {
    const midi = snapshotMidi({
      controllers: [
        ...on([2, 0, 1], 'controlChange', MOD, 0, 1),
        ...on([5, 4], 'controlChange', CUTOFF, 64, 1),
        ...on([0, 1], 'controlChange', MOD, 0, 2),
        ...on([0, 1], 'channelPressure', MOD, 0),
      ],
      programs: [],
    }, TITLES, NO_IDS);

    expect(midi.controllers).toStrictEqual([
      { type: 'controlChange', controller: 1, name: 'Mod Wheel', channels: [0, 1, 2], default: 0, target: 1 },
      { type: 'controlChange', controller: 1, name: 'Cutoff', channels: [4, 5], default: 64, target: 2 },
      { type: 'controlChange', controller: 2, name: 'Mod Wheel', channels: [0, 1], default: 0, target: 1 },
      { type: 'channelPressure', name: 'Mod Wheel', channels: [0, 1], default: 0, target: 1 },
    ]);
  });

  it('pitch bend, then control changes by number, then channel pressure, then by first channel; targets in that order', () => {
    const midi = snapshotMidi({
      controllers: [
        ...on([0], 'channelPressure', PRESSURE, 0),
        ...on([0], 'controlChange', CUTOFF, 64, 74),
        ...on([3], 'controlChange', PROGRAM, 1, 7),
        ...on([1], 'controlChange', MOD, 0, 7),
        ...on([0], 'pitchBend', BEND, 8192),
      ],
      programs: [],
    }, TITLES, NO_IDS);

    expect(midi.controllers.map((c) => [c.type, c.controller, c.channels[0], c.target])).toEqual([
      ['pitchBend', undefined, 0, 1],
      ['controlChange', 7, 1, 2],
      ['controlChange', 7, 3, 3],
      ['controlChange', 74, 0, 4],
      ['channelPressure', undefined, 0, 5],
    ]);
  });

  it('parameterId only for a catalog parameter, of a controller and of the programs', () => {
    const plugin: PluginMidi = {
      controllers: [...on([0], 'controlChange', CUTOFF, 64, 74), ...on([0], 'pitchBend', BEND, 8192)],
      programs: programs([0], PROGRAM, 8),
    };
    const hidden = snapshotMidi(plugin, TITLES, new Map([[CUTOFF, 'filter.cutoff']]));
    expect(hidden.controllers.map((c) => c.parameterId)).toEqual([undefined, 'filter.cutoff']);
    expect(hidden.controllers.map((c) => 'parameterId' in c)).toEqual([false, true]);
    expect(hidden.programs).toStrictEqual([{ channels: [0], count: 8 }]);

    const visible = snapshotMidi(plugin, TITLES, new Map([[PROGRAM, 'main.program']]));
    expect(visible.programs).toStrictEqual([{ channels: [0], count: 8, parameterId: 'main.program' }]);
  });

  it("an empty title becomes the type's name", () => {
    const midi = snapshotMidi(
      { controllers: on([0], 'channelPressure', PRESSURE, 0), programs: [] }, new Map([[PRESSURE, '']]), NO_IDS,
    );
    expect(midi.controllers.map((c) => c.name)).toEqual(['channelPressure']);
  });

  it('programs: one entry per parameter, by first channel', () => {
    const midi = snapshotMidi({
      controllers: [], programs: [...programs([9, 8], CUTOFF, 4), ...programs([1, 0, 2], PROGRAM, 8)],
    }, TITLES, NO_IDS);
    expect(midi.programs).toStrictEqual([{ channels: [0, 1, 2], count: 8 }, { channels: [8, 9], count: 4 }]);
  });

  it('no vstId, id or ParamID anywhere in the serialized member', () => {
    const text = JSON.stringify(snapshotMidi({
      controllers: [...on([0, 1], 'pitchBend', BEND, 8192), ...on([0, 1], 'controlChange', CUTOFF, 64, 74)],
      programs: programs([0, 1], PROGRAM, 8),
    }, TITLES, new Map([[CUTOFF, 'filter.cutoff']])));

    expect(text).toContain('filter.cutoff');
    expect(text).not.toMatch(/"(?:vstId|id)"/);
    expect(text).not.toContain('90000');
  });

  it('a plugin that listens to nothing: two empty lists', () => {
    expect(snapshotMidi({ controllers: [], programs: [] }, TITLES, NO_IDS)).toStrictEqual({ controllers: [], programs: [] });
  });
});
