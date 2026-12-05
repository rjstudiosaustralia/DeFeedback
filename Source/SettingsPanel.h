#pragma once

#include "AppConfig.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace defeedback
{
// A staged settings editor. No routing or plugin mutation occurs until Apply.
class SettingsPanel final : public juce::Component
{
public:
    using Apply = std::function<juce::String (const AppConfig&)>;

    SettingsPanel (AppConfig current, juce::StringArray inputs, juce::StringArray outputs, Apply apply)
        : draft (std::move (current)), inputNames (std::move (inputs)),
          outputNames (std::move (outputs)), onApply (std::move (apply))
    {
        processingLabel.setText ("PLUGIN PROCESSING", juce::dontSendNotification);
        processingMode.addItem ("Multicore", 1);
        processingMode.addItem ("Serial (one audio thread)", 2);
        processingMode.addItem ("Multicore + staggered warm-up", 3);
        processingMode.setSelectedId (draft.parallelProcessing ? (draft.staggerPluginWarmup ? 3 : 1) : 2,
                                      juce::dontSendNotification);
        processingMode.setTooltip ("Staggered warm-up feeds each active plugin a few silent blocks before live audio starts. This can spread periodic plugin load without adding round-trip latency. Changing this setting stops and mutes audio.");
        threadLimit.addItem ("Automatic thread limit", 1);
        for (int count = 1; count <= 64; ++count)
            threadLimit.addItem (juce::String (count) + " audio threads maximum", count + 1);
        threadLimit.setSelectedId (draft.maxProcessingThreads + 1, juce::dontSendNotification);
        threadLimit.setEnabled (draft.parallelProcessing);
        threadLimit.setTooltip ("Includes the device callback. The actual count is also limited by lanes, performance cores and the audio device. Try 4, 6 or 8 when plugins create their own workers.");
        processingMode.onChange = [this] { threadLimit.setEnabled (processingMode.getSelectedId() != 2); };
        modeLabel.setText ("PLUGIN FOR ALL LANES", juce::dontSendNotification);
        populatePlugins (allPlugins);
        allPlugins.setSelectedId (static_cast<int> (draft.pluginMode) + 1, juce::dontSendNotification);
        applyAllButton.onClick = [this]
        {
            commitPatches();
            draft.switchPluginMode (static_cast<PluginMode> (allPlugins.getSelectedId() - 1));
            rebuildPatches();
        };
        info.setText ("Choose a plugin for each lane, or apply one plugin to all lanes. Each lane remembers its plugin settings.\n"
                      "Applying processing, plugin or patch changes stops the engine and mutes all outputs.", juce::dontSendNotification);
        info.setFont (juce::FontOptions (13.0f));
        header.setText ("LANE", juce::dontSendNotification);
        pluginHeader.setText ("PLUGIN", juce::dontSendNotification);
        formatHeader.setText ("FORMAT", juce::dontSendNotification);
        inputHeader.setText ("INPUT PATCH", juce::dontSendNotification);
        outputHeader.setText ("OUTPUT PATCH", juce::dontSendNotification);
        viewport.setViewedComponent (&patches, false);
        viewport.setScrollBarsShown (true, false);
        applyButton.onClick = [this]
        {
            commitPatches();
            draft.parallelProcessing = processingMode.getSelectedId() != 2;
            draft.staggerPluginWarmup = processingMode.getSelectedId() == 3;
            draft.maxProcessingThreads = threadLimit.getSelectedId() - 1;
            const auto validation = validateExclusiveRoutes (draft.lanes);
            const auto result = validation.isNotEmpty() ? validation : onApply (draft);
            if (result.isEmpty()) close();
            else error.setText (result, juce::dontSendNotification);
        };
        cancelButton.onClick = [this] { close(); };
        error.setColour (juce::Label::textColourId, juce::Colour (0xffffb454));
        for (auto* component : std::initializer_list<juce::Component*> {
                 &processingLabel, &processingMode, &threadLimit, &modeLabel, &allPlugins, &applyAllButton, &info, &header, &pluginHeader, &inputHeader,
                 &outputHeader, &viewport, &applyButton, &cancelButton, &error })
            addAndMakeVisible (component);
        if (DEFEEDBACK_STEREO_PREVIEW) addAndMakeVisible (formatHeader);
        rebuildPatches();
        setSize (900, 640);
    }

    ~SettingsPanel() override { viewport.setViewedComponent (nullptr, false); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (18);
        processingLabel.setBounds (area.removeFromTop (22));
        auto processing = area.removeFromTop (34);
        processingMode.setBounds (processing.removeFromLeft (360));
        processing.removeFromLeft (12);
        threadLimit.setBounds (processing.removeFromLeft (360));
        area.removeFromTop (12);
        modeLabel.setBounds (area.removeFromTop (22));
        auto modes = area.removeFromTop (34);
        allPlugins.setBounds (modes.removeFromLeft (260));
        modes.removeFromLeft (8);
        applyAllButton.setBounds (modes.removeFromLeft (180));
        area.removeFromTop (8);
        info.setBounds (area.removeFromTop (48));
        auto buttons = area.removeFromBottom (36);
        applyButton.setBounds (buttons.removeFromRight (180));
        buttons.removeFromRight (8);
        cancelButton.setBounds (buttons.removeFromRight (100));
        error.setBounds (area.removeFromBottom (56));
        auto headers = area.removeFromTop (26);
        header.setBounds (headers.removeFromLeft (160));
        pluginHeader.setBounds (headers.removeFromLeft (210));
        if (DEFEEDBACK_STEREO_PREVIEW) formatHeader.setBounds (headers.removeFromLeft (92));
        inputHeader.setBounds (headers.removeFromLeft ((headers.getWidth() - 10) / 2));
        headers.removeFromLeft (10);
        outputHeader.setBounds (headers);
        viewport.setBounds (area);
        patches.setSize (viewport.getMaximumVisibleWidth(), juce::jmax (area.getHeight(), rows.size() * 44));
        for (int i = 0; i < rows.size(); ++i)
        {
            auto row = juce::Rectangle<int> (0, i * 44, patches.getWidth(), 38);
            rows[i]->label.setBounds (row.removeFromLeft (160));
            rows[i]->plugin.setBounds (row.removeFromLeft (200));
            row.removeFromLeft (10);
            if (DEFEEDBACK_STEREO_PREVIEW) rows[i]->format.setBounds (row.removeFromLeft (92).reduced (0, 1));
            rows[i]->input.setBounds (row.removeFromLeft ((row.getWidth() - 10) / 2));
            row.removeFromLeft (10);
            rows[i]->output.setBounds (row);
        }
    }

private:
    struct PatchRow { juce::Label label; juce::ComboBox plugin, format, input, output; };

    static void populatePlugins (juce::ComboBox& combo)
    {
        combo.addItem ("De-Feedback", 1);
        combo.addItem ("Clear Voice Live 1.1", 2);
        combo.addItem ("VoiceISO", 3);
    }

    void close()
    {
        if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
            window->exitModalState (0);
    }

    void commitPatches()
    {
        for (int i = 0; i < rows.size(); ++i)
        {
            draft.lanes.getReference (i).selectPlugin (static_cast<PluginMode> (rows[i]->plugin.getSelectedId() - 1));
            draft.lanes.getReference (i).stereo = rows[i]->format.getSelectedId() == 2;
            draft.lanes.getReference (i).inputChannel = rows[i]->input.getSelectedId() - 1;
            draft.lanes.getReference (i).outputChannel = rows[i]->output.getSelectedId() - 1;
        }
    }

    static void populateRoutes (juce::ComboBox& combo, const juce::StringArray& names, int selected, bool stereo)
    {
        combo.clear (juce::dontSendNotification);
        const int count = juce::jmax (0, names.size() - (stereo ? 1 : 0));
        for (int ch = 0; ch < count; ++ch)
        {
            auto label = juce::String (ch + 1);
            if (stereo) label += " + " + juce::String (ch + 2);
            label += " - " + names[ch];
            if (stereo) label += " / " + names[ch + 1];
            combo.addItem (label, ch + 1);
        }
        if (selected >= count && selected < std::numeric_limits<int>::max())
        {
            combo.addItem (juce::String (selected + 1) + " - Unavailable", selected + 1);
            combo.setItemEnabled (selected + 1, false);
        }
        if (selected < std::numeric_limits<int>::max())
            combo.setSelectedId (selected + 1, juce::dontSendNotification);
    }

    void rebuildPatches()
    {
        rows.clear();
        for (const auto& lane : draft.lanes)
        {
            auto* row = rows.add (new PatchRow());
            row->label.setText (juce::String (lane.id) + "  " + lane.name, juce::dontSendNotification);
            populatePlugins (row->plugin);
            row->plugin.setSelectedId (static_cast<int> (lane.pluginMode) + 1, juce::dontSendNotification);
            row->plugin.setTitle (lane.name + " plugin");
            patches.addAndMakeVisible (row->plugin);
            row->format.addItem ("Mono", 1);
            row->format.addItem ("Stereo", 2);
            row->format.setSelectedId (lane.channelCount(), juce::dontSendNotification);
            row->format.setTitle (lane.name + " channel format");
            if (DEFEEDBACK_STEREO_PREVIEW) patches.addAndMakeVisible (row->format);
            row->input.setTitle (lane.name + " input patch");
            row->output.setTitle (lane.name + " output patch");
            populateRoutes (row->input, inputNames, lane.inputChannel, lane.stereo);
            populateRoutes (row->output, outputNames, lane.outputChannel, lane.stereo);
            row->format.onChange = [this, row]
            {
                const bool stereo = row->format.getSelectedId() == 2;
                populateRoutes (row->input, inputNames, row->input.getSelectedId() - 1, stereo);
                populateRoutes (row->output, outputNames, row->output.getSelectedId() - 1, stereo);
            };
            patches.addAndMakeVisible (row->label);
            patches.addAndMakeVisible (row->input);
            patches.addAndMakeVisible (row->output);
        }
        error.setText ("Clear Voice: 48 / 96 / 192 kHz. CPU and latency changes require a stopped engine.\n"
                       "VoiceISO: choose Full / Lite in the lane's UI on the Mac with the engine stopped.",
                       juce::dontSendNotification);
        resized();
    }

    AppConfig draft;
    juce::StringArray inputNames, outputNames;
    Apply onApply;
    juce::Label processingLabel;
    juce::ComboBox processingMode, threadLimit;
    juce::Label modeLabel, info, header, pluginHeader, formatHeader, inputHeader, outputHeader, error;
    juce::ComboBox allPlugins;
    juce::TextButton applyAllButton { "APPLY TO ALL LANES" };
    juce::Viewport viewport;
    juce::Component patches;
    juce::OwnedArray<PatchRow> rows;
    juce::TextButton applyButton { "APPLY SETTINGS" }, cancelButton { "CANCEL" };
};
}
