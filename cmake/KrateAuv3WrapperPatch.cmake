# ==============================================================================
# KrateAuv3WrapperPatch.cmake - the AUv3 wrapper sends the plug-in's MIDI output
# ==============================================================================
# The SDK's AUv3Wrapper.mm hands process() an EventList for its output events and never reads it, names no MIDI output
# and never clears the list: no AUv3 host got a note from Gradus or Ruinae (Gradus audit GRA-F201). The AUv2 wrapper
# sends the same events (auwrapper.mm, processOutputEvents). As in KrateVstguiPatch.cmake the library compiles a
# corrected copy, written to the build directory, in place of the original; the submodule's working tree is never
# touched, and configure fails unless each text to replace is there exactly once.
#
# A plug-in without an event output bus (midiOutCount == 0) names no MIDI output and sends nothing, as before.
#
# Two uses:
#   - included by the root CMakeLists.txt after the auv3wrapper directory (macOS, Xcode): patches auv3_wrapper_macos,
#     and auv3_wrapper_ios where that target exists (both compile the same file);
#   - cmake -DKRATE_AUV3_PATCH_DIR=<dir> -P cmake/KrateAuv3WrapperPatch.cmake, on any OS: only writes
#     <dir>/AUv3Wrapper.mm, for tools/check-auv3-midi-output.js.
# Tests: that script (every OS) and plugins/gradus/tests/unit/vst/auv3_midi_output_test.mm (macOS).
# Remove the patch when the SDK's wrapper sends the output events itself.
# ==============================================================================

# Replaces the one occurrence of `find` in the variable named by `text_var`; fails configure otherwise.
function(_krate_auv3_replace_once text_var original find replace)
    string(FIND "${${text_var}}" "${find}" _first)
    string(FIND "${${text_var}}" "${find}" _last REVERSE)
    if(_first EQUAL -1 OR NOT _first EQUAL _last)
        message(FATAL_ERROR
            "KrateAuv3WrapperPatch: expected exactly one '${find}' in ${original}.\n"
            "The VST3 SDK changed this file. If its internalRenderBlock now sends outputEvents to the host, remove "
            "cmake/KrateAuv3WrapperPatch.cmake; otherwise update it.")
    endif()
    string(REPLACE "${find}" "${replace}" _text "${${text_var}}")
    set(${text_var} "${_text}" PARENT_SCOPE)
endfunction()

# Writes the corrected copy of `original` to `patched`.
function(_krate_auv3_write_patched_copy original patched)
    file(READ "${original}" _text)

    # Each text to find is one line: the checkout may hold LF or CRLF.
    set(_include [==[#import "public.sdk/source/vst/utility/mpeprocessor.h"]==])
    _krate_auv3_replace_once(_text "${original}" "${_include}"
        "#import \"public.sdk/source/vst/utility/midiconvert.h\"\n${_include}")

    # Room for 2048 events, as the SDK's BaseWrapper has; a dense Gradus pattern needs more than 128 in one call.
    _krate_auv3_replace_once(_text "${original}" "outputEvents.setMaxSize (128);" "outputEvents.setMaxSize (2048);")

    set(_count "int32 midiOutCount; // currently only 0 or 1 supported")
    _krate_auv3_replace_once(_text "${original}" "${_count}"
        "${_count}\n\tAUMIDIOutputEventBlock midiOutputBlock; // Krate patch: the host's, while the render resources are allocated")

    set(_method "- (BOOL)canProcessInPlace")
    string(CONCAT _names [==[// Krate patch (cmake/KrateAuv3WrapperPatch.cmake)
- (NSArray<NSString*>*)MIDIOutputNames
{
	return midiOutCount > 0 ? @[ @"MIDI Out" ] : @[];
}

//------------------------------------------------------------------------
]==] "${_method}")
    _krate_auv3_replace_once(_text "${original}" "${_method}" "${_names}")

    # The host sets its block before it allocates the render resources.
    _krate_auv3_replace_once(_text "${original}" "transportContext = nil;"
        "transportContext = nil;\n\n\tmidiOutputBlock = self.MIDIOutputEventBlock;")
    _krate_auv3_replace_once(_text "${original}" "transportContext = nullptr;"
        "transportContext = nullptr;\n\tmidiOutputBlock = nil;")

    set(_process "audioProcessor->process (processData);")
    string(CONCAT _forward "${_process}" [==[


		  // Krate patch (cmake/KrateAuv3WrapperPatch.cmake): the notes go to the host, as in the AUv2 wrapper
		  const int32 numOutputEvents =
			  (midiOutputBlock && midiOutCount > 0) ? outputEvents.getEventCount () : 0;
		  for (int32 i = 0; i < numOutputEvents; i++)
		  {
			  Event e {};
			  if (outputEvents.getEvent (i, e) != kResultTrue)
				  break;

			  uint8_t bytes[3] = {};
			  if (e.type == Event::kNoteOnEvent)
			  {
				  bytes[0] = static_cast<uint8_t> (0x90 | (e.noteOn.channel & 0x0F));
				  bytes[1] = static_cast<uint8_t> (e.noteOn.pitch & 0x7F);
				  bytes[2] = midi7BitFromNormalized (e.noteOn.velocity);
			  }
			  else if (e.type == Event::kNoteOffEvent)
			  {
				  bytes[0] = static_cast<uint8_t> (0x80 | (e.noteOff.channel & 0x0F));
				  bytes[1] = static_cast<uint8_t> (e.noteOff.pitch & 0x7F);
				  bytes[2] = midi7BitFromNormalized (e.noteOff.velocity);
			  }
			  else
				  continue;

			  midiOutputBlock (static_cast<AUEventSampleTime> (timestamp->mSampleTime) + e.sampleOffset, 0,
			                   3, bytes);
		  }
		  outputEvents.clear ();]==])
    _krate_auv3_replace_once(_text "${original}" "${_process}" "${_forward}")

    # Written only when it changes, so a reconfigure does not recompile it.
    set(_existing "")
    if(EXISTS "${patched}")
        file(READ "${patched}" _existing)
    endif()
    if(NOT _existing STREQUAL _text)
        file(WRITE "${patched}" "${_text}")
    endif()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE)
    if(NOT KRATE_AUV3_PATCH_DIR)
        message(FATAL_ERROR "KrateAuv3WrapperPatch: pass -DKRATE_AUV3_PATCH_DIR=<dir> before -P")
    endif()
    _krate_auv3_write_patched_copy(
        "${CMAKE_CURRENT_LIST_DIR}/../extern/vst3sdk/public.sdk/source/vst/auv3wrapper/Shared/AUv3Wrapper.mm"
        "${KRATE_AUV3_PATCH_DIR}/AUv3Wrapper.mm")
    return()
endif()

if(NOT TARGET auv3_wrapper_macos)
    message(FATAL_ERROR "KrateAuv3WrapperPatch: there is no auv3_wrapper_macos target to patch")
endif()

function(krate_patch_auv3_wrapper)
    # Spelled as the SDK's CMakeLists.txt lists it, so the source properties below reach it.
    set(_original "${SDK_ROOT}/public.sdk/source/vst/auv3wrapper/Shared/AUv3Wrapper.mm")
    set(_patched "${CMAKE_BINARY_DIR}/krate_auv3_patch/AUv3Wrapper.mm")
    _krate_auv3_write_patched_copy("${_original}" "${_patched}")
    # A submodule update reruns configure, and with it this patch.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_original}")

    # The original stays listed in the target but is no longer compiled; the copy takes its place. The copy lives
    # outside the SDK's tree, so its #import "AUv3Wrapper.h" resolves through the original's directory.
    get_filename_component(_original_dir "${_original}" DIRECTORY)
    foreach(_target IN ITEMS auv3_wrapper_macos auv3_wrapper_ios)
        if(TARGET ${_target})
            set_source_files_properties("${_original}" TARGET_DIRECTORY ${_target} PROPERTIES HEADER_FILE_ONLY TRUE)
            target_sources(${_target} PRIVATE "${_patched}")
            set_source_files_properties("${_patched}" TARGET_DIRECTORY ${_target}
                PROPERTIES INCLUDE_DIRECTORIES "${_original_dir}")
        endif()
    endforeach()
endfunction()

krate_patch_auv3_wrapper()
