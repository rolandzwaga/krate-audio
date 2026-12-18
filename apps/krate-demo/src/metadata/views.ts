// The two views of a snapshot (specs/krate-demo-phase6/plan.md section 3.13; FR-002, FR-037): the authoring view for
// the file's author, the adapter maps for the host.

import type { ParameterIdMap, PresetPathMap } from '../host/index.ts';
import type { VstParamId } from '../host/types.ts';
import { MetadataError } from './errors.ts';
import { validateAuthoringViewShape } from './schemas.ts';
import type { AuthoringView, Snapshot } from './types.ts';

/** `snapshot.authoring` after its schema check; `snapshot_invalid` otherwise. */
export function authoringView(snapshot: Snapshot): AuthoringView {
  const issues = validateAuthoringViewShape(snapshot.authoring);
  if (issues.length > 0) {
    const lines = issues.map((i) => `${i.instancePath === '' ? '/' : i.instancePath}: ${i.keyword}: ${i.message}`);
    throw new MetadataError('snapshot_invalid', `the snapshot's authoring view is invalid:\n${lines.join('\n')}`, { issues });
  }
  return snapshot.authoring;
}

/**
 * The adapter view as Phase 5's maps (src/host/types.ts:16-17). `title` is never passed to the parameter map, nor
 * `sha256` to the preset map.
 */
export function adapterMaps(snapshot: Snapshot): { readonly parameterMap: ParameterIdMap; readonly presetMap: PresetPathMap } {
  return {
    parameterMap: {
      entries: snapshot.adapter.parameters.map(({ semanticId, vstId }) => ({ semanticId, vstId: vstId as VstParamId })),
    },
    presetMap: { entries: snapshot.adapter.presets.map(({ presetId, path }) => ({ presetId, path })) },
  };
}
