// SC-017 (specs/krate-demo-phase7/spec.md; plan section 3.4; tasks.md T012): the validator's host profile equals what
// the host declares in contracts/host-protocol/host-capabilities.schema.json, and both constants are deep-frozen.
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { DEFAULT_RUN_CONFIGURATION, HOST_PROFILE } from '../../src/validator/host-profile.ts';

const CAPABILITIES_FILE = fileURLToPath(
  new URL('../../contracts/host-protocol/host-capabilities.schema.json', import.meta.url),
);

interface MidiDocument {
  readonly properties: { readonly supported: { readonly const: unknown }; readonly unsupported: { readonly const: unknown } };
}

interface CapabilitiesSchema {
  readonly $defs: {
    readonly capabilities: {
      readonly properties: {
        readonly midi: { readonly oneOf: readonly [MidiDocument, MidiDocument] };
        readonly sampleRates: { readonly const: unknown };
        readonly blockSize: { readonly properties: { readonly min: { readonly const: unknown }; readonly max: { readonly const: unknown } } };
        readonly presentation: { readonly properties: { readonly rung: { readonly enum: readonly unknown[] } } };
      };
    };
  };
}

const capabilities = (JSON.parse(fs.readFileSync(CAPABILITIES_FILE, 'utf8')) as CapabilitiesSchema).$defs.capabilities
  .properties;
// The second of the two documents: this host. The first is a host without controllers and programs
// (specs/krate-demo-phase25/plan.md section 4.3).
const midi = capabilities.midi.oneOf[1].properties;

describe('host profile', () => {
  it('SC-017 the host profile equals host-capabilities.schema.json', () => {
    expect(HOST_PROFILE.midi.supported).toEqual(midi.supported.const);
    expect(HOST_PROFILE.midi.unsupported).toEqual(midi.unsupported.const);
    expect(HOST_PROFILE.midi).toEqual({
      supported: ['noteOn', 'noteOff', 'controlChange', 'pitchBend', 'channelPressure', 'programChange'], unsupported: [],
    });
    expect(HOST_PROFILE.sampleRates).toEqual(capabilities.sampleRates.const);
    expect(HOST_PROFILE.sampleRates).toEqual([44100, 48000, 88200, 96000, 176400, 192000]);
    expect(HOST_PROFILE.blockSize.min).toBe(capabilities.blockSize.properties.min.const);
    expect(HOST_PROFILE.blockSize.max).toBe(capabilities.blockSize.properties.max.const);
  });

  it('Phase 12: rung 2, which the host may report, and page selection', () => {
    expect(HOST_PROFILE.presentationRung).toBe(2);
    expect(HOST_PROFILE.pageSelection).toBe(true);
    expect(capabilities.presentation.properties.rung.enum).toContain(HOST_PROFILE.presentationRung);
  });

  it('DS17 the default run configuration is 48 kHz, block 256, stereo', () => {
    expect(DEFAULT_RUN_CONFIGURATION).toEqual({ sampleRate: 48000, blockSize: 256, channels: 'stereo' });
  });

  it('both constants are deep-frozen', () => {
    expect(Object.isFrozen(HOST_PROFILE)).toBe(true);
    expect(Object.isFrozen(HOST_PROFILE.midi)).toBe(true);
    expect(Object.isFrozen(HOST_PROFILE.midi.supported)).toBe(true);
    expect(Object.isFrozen(HOST_PROFILE.midi.unsupported)).toBe(true);
    expect(Object.isFrozen(HOST_PROFILE.sampleRates)).toBe(true);
    expect(Object.isFrozen(HOST_PROFILE.blockSize)).toBe(true);
    expect(Object.isFrozen(DEFAULT_RUN_CONFIGURATION)).toBe(true);
  });

  it('assigning to a default throws TypeError', () => {
    expect(() => {
      (DEFAULT_RUN_CONFIGURATION as { sampleRate: number }).sampleRate = 44100;
    }).toThrow(TypeError);
    expect(DEFAULT_RUN_CONFIGURATION.sampleRate).toBe(48000);
  });
});
