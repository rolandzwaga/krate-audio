; Membrum VST3 Plugin Installer
; Inno Setup Script
;
; This script is compiled by the release workflow using Inno Setup
; to create a Windows installer for the Membrum VST3 plugin.

#define AppName "Membrum"
#define AppPublisher "Krate Audio"
#define AppURL "https://github.com/rolandzwaga/krate-audio"
#define AppCopyright "Copyright (c) 2026 Krate Audio"
; Version is passed from the release workflow via /DVersion=x.x.x
#ifndef Version
  #define Version "0.0.0"
#endif

[Setup]
; Unique application ID (GUID) - generated for Membrum
AppId={{B7E3C9D1-4A5F-4F2B-9E8C-3D6F1A8B2C5E}
AppName={#AppName}
AppVersion={#Version}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
AppCopyright={#AppCopyright}

; Installation directory - VST3 standard location with vendor folder
DefaultDirName={commonpf}\Common Files\VST3\Krate Audio\Membrum
; No user-selectable program group needed for a plugin
DisableProgramGroupPage=yes

; Output file naming
OutputDir=.
OutputBaseFilename=Membrum-{#Version}-Windows-x64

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
; Copy the entire Membrum.vst3 bundle recursively
; Source path is relative to where the workflow runs (artifact extraction location)
Source: "Membrum.vst3\*"; DestDir: "{app}\Membrum.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
; Install changelog with the plugin
Source: "CHANGELOG.txt"; DestDir: "{app}\Membrum.vst3"; Flags: ignoreversion
; Factory kit presets - install to the Membrum runtime preset path
; ({commonappdata} = C:\ProgramData on modern Windows). The kit-preset
; PresetManager uses pluginName="Membrum/Kits" which resolves to this path.
Source: "presets\*"; DestDir: "{commonappdata}\Krate Audio\Membrum\Kits"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; Membrum 1.1.5 was published with Innexus's 54 factory presets instead of its own. [Files] only adds and
; overwrites, so without these an upgrade keeps them. Exact file names only; a user's own presets are in Documents.
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Brass_Section.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Breathy_Flute.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Clarinet_Reed.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Didgeridoo.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Flute_Breath.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Horn_Swell.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Reed_Buzz.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds\Woodwind_Choir.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Cymbal_Wash.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Gamelan_Gong.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Metallic_Ring.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Noise_Burst.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Struck_Metal.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Tonal_Percussion.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Tuned_Drum.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc\Wood_Block.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Alien_Transmission.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Bowed_Glass.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Chaos_Machine.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Field_Recording.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Glass_Resonance.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Industrial_Reson.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound\Object_Study.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Electric_Piano.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Glass_Bells.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Hollow_Organ.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Mallet_Bright.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Music_Box.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Organ_Sustain.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Piano_Attack.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys\Struck_Marimba.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Ambient_Wash.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Bowed_Ambient.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Crystalline_Bed.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Drone_Engine.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Evolving_Texture.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Feedback_Drone.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Frozen_Cathedral.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones\Frozen_Pad.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Bowed_Cello.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Bowed_Sustain.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Cello_Warmth.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Guitar_Harmonics.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Piano_Harmonics.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Plucked_Decay.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Plucked_Guitar.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\Sitar_Drone.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings\String_Ensemble.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice\Choir_Sustain.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice\Ethereal_Soprano.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice\Formant_Shimmer.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice\Speech_Texture.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice\Vocal_Drone.vstpreset"
Type: files; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice\Vocal_Freeze.vstpreset"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Brass and Winds"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Drums and Perc"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Found Sound"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Keys"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Pads and Drones"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Strings"
Type: dirifempty; Name: "{commonappdata}\Krate Audio\Membrum\Kits\Voice"

[Icons]
; No desktop icons needed for a VST plugin

[Registry]
; No registry entries needed - VST3 hosts scan the standard directory

[UninstallDelete]
; Clean up the entire plugin directory on uninstall
Type: filesandordirs; Name: "{app}\Membrum.vst3"

[Code]
// Display a message after installation
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    // Installation complete - no action needed
  end;
end;
