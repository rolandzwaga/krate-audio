; Seraphis VST3 Plugin Installer
; Inno Setup Script
;
; This script is compiled by the release workflow using Inno Setup
; to create a Windows installer for the Seraphis VST3 plugin.

#define AppName "Seraphis"
#define AppPublisher "Krate Audio"
#define AppURL "https://github.com/rolandzwaga/krate-audio"
#define AppCopyright "Copyright (c) 2026 Krate Audio"
; Version is passed from the release workflow via /DVersion=x.x.x
#ifndef Version
  #define Version "0.0.0"
#endif

[Setup]
; Unique application ID (GUID) - generated for Seraphis
AppId={{13374501-3449-485E-A0F7-E7A3D28E12E9}
AppName={#AppName}
AppVersion={#Version}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
AppCopyright={#AppCopyright}

; Installation directory - VST3 standard location with vendor folder
DefaultDirName={commonpf}\Common Files\VST3\Krate Audio\Seraphis
; No user-selectable program group needed for a plugin
DisableProgramGroupPage=yes

; Output file naming
OutputDir=.
OutputBaseFilename=Seraphis-{#Version}-Windows-x64

; Compression settings
Compression=lzma2
SolidCompression=yes

; Require admin privileges for system-wide installation
PrivilegesRequired=admin

; Allow upgrade installations without uninstall
UsePreviousAppDir=yes

; Installer appearance
WizardStyle=modern
SetupIconFile=compiler:SetupClassicIcon.ico

; Show changelog before installation
InfoBeforeFile=CHANGELOG.txt

; Architecture
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
; Copy the entire Seraphis.vst3 bundle recursively
; Source path is relative to where the workflow runs (artifact extraction location)
Source: "Seraphis.vst3\*"; DestDir: "{app}\Seraphis.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
; Install changelog with the plugin
Source: "CHANGELOG.txt"; DestDir: "{app}\Seraphis.vst3"; Flags: ignoreversion
; Factory presets - install to system-wide presets location
; {commonappdata} = C:\ProgramData on modern Windows
Source: "presets\*"; DestDir: "{commonappdata}\Krate Audio\Seraphis"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; Seraphis 1.1.4 was published with Ruinae's 168 factory presets instead of its own. [Files] only adds and
; overwrites, so without these an upgrade keeps them. Exact file names only; a user's own presets are in Documents.
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Acid\Acid_Line_303.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Acid\Digital_Acid_Stab.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Chords\Cathedral_Triads.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Chords\Dorian_Cascade.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Chords\Lydian_Aurora.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Chords\Minor_7th_Pulse.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Chords\Stab_Machine.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Classic\Pulse_Climb.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Classic\Triplet_Bounce.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Classic\Vowel_Descent.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Euclidean\Granular_Samba.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Euclidean\Marimba_Bossa.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Euclidean\Obsidian_Tresillo.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Generative\Chaos_Garden.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Generative\Vox_Oracle.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation\Arp_Chaos_Matrix.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation\Arp_FX_Depth.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation\Arp_Filter_Sweep.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation\Arp_Morph_Sequence.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation\Arp_Self_Modulator.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation\Arp_Tilt_Cascade.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Performance\Fill_Cascade.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Performance\Ratio_Stutter.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Polymetric\3x5x7_Evolving.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Polymetric\Reich_Drift.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Acid_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Additive_Sub.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Anvil_Ring.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Auto_Wah.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Bitrot.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Echo_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\FM_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Fifth_Cellar.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Foldback.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Gravel_Pit.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Gut_String.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Lorenz_Maw.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Massive.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Phase_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Reese.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Sub_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Swarm_Sub.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Sync_Fist.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Vocal_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Bass\Wobble.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Benjolin_Drift.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Chaos_Machine.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Double_Fold.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Dub_Chamber.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\FM_Grunge.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Fission_Cloud.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Folded_Scream.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Frozen_Spectral.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Glass_Automaton.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Glossolalia.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Grain_Reactor.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Inharmonic_Bells.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Living_Harmonics.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Lorenz_Choir.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Particle_Storm.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Rusted_Circuit.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Sinew.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Tidal_Breath.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Tidal_Lock.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental\Vox_Automata.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Aurora_Bell.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Chaos_Siren.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Clangourous.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Comb_Razor.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Fifth_Column.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Foldbeast.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Grain_Storm.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Octave_Titan.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\PD_Warp.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\PWM_Sweep.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Particle_Beam.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Phase_Lead.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Regal_Fanfare.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Self_Osc_Ping.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Spectral_Slide.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Supersaw.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Sync_Screamer.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Tape_Drive.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Third_Voice.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Leads\Vox_Machina.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Modulation\Macro_Performer.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Modulation\Modulation_Maze.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Modulation\Velocity_Canvas.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Arctic_Frost.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Brass_Regiment.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Cathedral_Organ.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Choir.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Crystal_Choir.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Dark_Matter.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Deep_Cavern.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Dreamscape.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Formant_Sea.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Frozen_Time.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Glass_Shimmer.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Harmonic_Heaven.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Nebula_Rise.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Quantum_Field.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Solar_Flare.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Spectral_Drift.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Velvet_Strings.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Warm_Analog.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Warm_Tape.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Pads\Xenoform.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Acid_Gate.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Bounce_Lead.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Chaos_Step.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Choppy_Texture.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Comb_Runner.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Duck_Runner.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Euclid_Pluck.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Euclidean_Bells.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Fold_Groove.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Fractal_Grid.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Gate_Ladder.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Gate_Strings.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Glitch_Step.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Grain_Scatter.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Granular_Cascade.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Half_Time_Crush.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Harmony_Gate.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Noise_Tick.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\PWM_Strut.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Phase_Pulse.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Polymeter_Pulse.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Ratchet_Bell.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Ratchet_Fury.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Ring_Pulse.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Ring_Sequence.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Rossler_Riot.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Sidechain_Sync.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Sidechain_Wash.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Spectral_Chop.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Spectral_Ratchet.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Stutter_Bass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Sub_Pulse_Grid.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Swing_Vox.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Sync_Ratchet.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Tape_Groove.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Tape_Shuffle.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Trance_Gate_Pad.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Vapor_Arp.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Vowel_Sequencer.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic\Wobble_Gate.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Abyssal.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Attractor_Storm.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Binary_Rain.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Casio_Nebula.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Chaos_Wind.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Degauss_Drift.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Digital_Decay.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Ferric_Storm.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Grain_Destroy.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Granular_Fog.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Metal_Resonance.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Origami_Cloud.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Particle_Cloud.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Ping_Garden.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Rosin_Halo.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Shimmer_Verb.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Spectral_Ghost.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Spectral_Wash.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Vowel_Cloud.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Seraphis\Textures\Vowel_Ghost.vstpreset"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Acid"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Chords"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Classic"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Euclidean"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Generative"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Modulation"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Performance"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Arp Polymetric"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Bass"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Experimental"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Leads"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Modulation"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Seraphis\Rhythmic"

[Icons]
; No desktop icons needed for a VST plugin

[Registry]
; No registry entries needed - VST3 hosts scan the standard directory

[UninstallDelete]
; Clean up the entire plugin directory on uninstall
Type: filesandordirs; Name: "{app}\Seraphis.vst3"

[Code]
// Display a message after installation
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    // Installation complete - no action needed
  end;
end;
