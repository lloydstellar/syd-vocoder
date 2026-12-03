# One addition to JUCE's VST3 wrapper: it tells the plugin when the host switches the MIDI
# input event bus on or off (IComponent::activateBus), through a new virtual function
# VST3ClientExtensions::midiInputBusActivated. JUCE keeps that state to itself otherwise.
# Syd Vocoder uses it to see that Ableton Live put it on an audio track.
#
# Done as a text replacement on two lines, so it works on a fresh download, on a JUCE folder
# given with FETCHCONTENT_SOURCE_DIR_JUCE and with Windows line endings. Applying it twice
# changes nothing. If a JUCE update moves the lines, configuring stops with an error.

function(syd_patch_file file anchor replacement marker)
    file(READ "${file}" text)
    string(FIND "${text}" "${marker}" done)
    if(NOT done EQUAL -1)
        return()
    endif()
    string(FIND "${text}" "${anchor}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "JUCE patch: \"${anchor}\" not found in ${file}. Update cmake/juce_patch.cmake for this JUCE version.")
    endif()
    string(REPLACE "${anchor}" "${replacement}" text "${text}")
    # file(READ) drops the carriage returns; put them back where the file had them.
    file(READ "${file}" head LIMIT 4096 HEX)
    string(FIND "${head}" "0d0a" crlf)
    if(NOT crlf EQUAL -1)
        string(REPLACE "\n" "\r\n" text "${text}")
    endif()
    file(WRITE "${file}" "${text}")
    message(STATUS "JUCE patch applied to ${file}")
endfunction()

set(_marker "midiInputBusActivated")

syd_patch_file("${juce_SOURCE_DIR}/modules/juce_audio_processors_headless/utilities/juce_VST3ClientExtensions.h"
    "virtual bool getPluginHasMainInput() const  { return true; }"
    "virtual bool getPluginHasMainInput() const  { return true; }

    /** Syd Vocoder patch (cmake/juce_patch.cmake): called when the host switches the
        plugin's MIDI input event bus on or off. */
    virtual void midiInputBusActivated (bool) {}"
    "${_marker}")

syd_patch_file("${juce_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp"
    "isMidiInputBusEnabled = (state != 0);"
    "isMidiInputBusEnabled = (state != 0);

                if (auto* extensions = pluginInstance->getVST3ClientExtensions())
                    extensions->midiInputBusActivated (state != 0);"
    "${_marker}")
