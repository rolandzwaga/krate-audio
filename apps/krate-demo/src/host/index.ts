/**
 * VST host adapter: load the plugin, set parameters, send MIDI, manage state, through the demo host process (roadmap
 * component table, `Krate-demo-roadmap.md:259`). Built in Phase 5, which defines its operations.
 */
export interface HostAdapter {
  readonly component: 'host';
}
