// What the host supports and the default run configuration (specs/krate-demo-phase7/plan.md section 3.4; spec DS13,
// DS17). The values mirror contracts/host-protocol/host-capabilities.schema.json, its `midi` the second document there
// (SC-017's test asserts it; specs/krate-demo-phase25/spec.md FR-008, FR-040). Both constants are deep-frozen
// at module load, so no caller can change the defaults every validation reads.

import type { ControllerType } from '../host/midi.ts';

/** Freezes `value` and every object and array it reaches; returns it. */
function deepFreeze<T>(value: T): T {
  if (typeof value === 'object' && value !== null && !Object.isFrozen(value)) {
    Object.freeze(value);
    for (const member of Object.values(value)) deepFreeze(member);
  }
  return value;
}

export interface HostProfile {
  readonly midi: { readonly supported: readonly ('noteOn' | 'noteOff' | ControllerType | 'programChange')[];
    readonly unsupported: readonly ('controlChange' | 'pitchBend')[] };
  readonly sampleRates: readonly number[];
  readonly blockSize: { readonly min: number; readonly max: number };
  readonly presentationRung: 2;
  readonly pageSelection: true; // by the tabs of the plugin's presentation schema
}

export const HOST_PROFILE: HostProfile = deepFreeze({
  midi: { supported: ['noteOn', 'noteOff', 'controlChange', 'pitchBend', 'channelPressure', 'programChange'], unsupported: [] },
  sampleRates: [44100, 48000, 88200, 96000, 176400, 192000],
  blockSize: { min: 32, max: 4096 },
  presentationRung: 2,
  pageSelection: true,
});

export interface RunConfiguration { readonly sampleRate: number; readonly blockSize: number; readonly channels: 'stereo' | 'mono' }

/** DS17's default: 48 kHz, block 256, stereo. */
export const DEFAULT_RUN_CONFIGURATION: RunConfiguration = deepFreeze({ sampleRate: 48000, blockSize: 256, channels: 'stereo' });

export interface PluginFacts {
  readonly buses: { readonly audioInputs: readonly { readonly name: string; readonly channels: number }[];
    readonly audioOutputs: readonly { readonly name: string; readonly channels: number }[]; readonly eventInputs: number };
  readonly tailSamples?: string; // WirePluginLoadResult.tailSamples, src/host/protocol.ts:101
}
