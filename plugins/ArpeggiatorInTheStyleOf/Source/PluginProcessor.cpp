#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

ArpeggiatorInTheStyleOfAudioProcessor::ArpeggiatorInTheStyleOfAudioProcessor()
    : AudioProcessor (BusesProperties()),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    styleParam           = apvts.getRawParameterValue ("style");
    subdivisionParam     = apvts.getRawParameterValue ("subdivision");
    varianceParam        = apvts.getRawParameterValue ("variance");
    octaveSpanParam      = apvts.getRawParameterValue ("octaveSpan");
    gateParam            = apvts.getRawParameterValue ("gate");
    swingRubatoParam     = apvts.getRawParameterValue ("swingRubato");
    tempoParam           = apvts.getRawParameterValue ("tempo");
    hostSyncParam        = apvts.getRawParameterValue ("hostSync");
    latchParam           = apvts.getRawParameterValue ("latch");
    harmonizeSingleParam = apvts.getRawParameterValue ("harmonizeSingle");
    auditionParam        = apvts.getRawParameterValue ("audition");
}

juce::AudioProcessorValueTreeState::ParameterLayout ArpeggiatorInTheStyleOfAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "style", 1 },
        "Artist Style",
        arpstyle::getArtistChoices(),
        0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "subdivision", 1 },
        "Note Subdivision",
        arpstyle::getSubdivisionChoices(),
        static_cast<int> (arpstyle::SubdivisionId::Sixteenth)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "variance", 1 },
        "Variance",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.005f),
        0.25f));

    params.push_back (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "octaveSpan", 1 },
        "Octave Span",
        1, 3, 2));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "gate", 1 },
        "Gate",
        juce::NormalisableRange<float> (0.15f, 1.30f, 0.01f),
        0.82f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swingRubato", 1 },
        "Swing / Rubato",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.005f),
        0.10f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tempo", 1 },
        "Internal Tempo",
        juce::NormalisableRange<float> (40.0f, 220.0f, 0.5f),
        112.0f,
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "hostSync", 1 },
        "Host Sync",
        true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "latch", 1 },
        "Latch / Hold",
        false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "harmonizeSingle", 1 },
        "1-Note Voicing",
        true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "audition", 1 },
        "Standalone Audition",
        true));

    return { params.begin(), params.end() };
}

const juce::String ArpeggiatorInTheStyleOfAudioProcessor::getName() const { return JucePlugin_Name; }
bool ArpeggiatorInTheStyleOfAudioProcessor::acceptsMidi() const { return true; }
bool ArpeggiatorInTheStyleOfAudioProcessor::producesMidi() const { return true; }
bool ArpeggiatorInTheStyleOfAudioProcessor::isMidiEffect() const { return true; }
double ArpeggiatorInTheStyleOfAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int ArpeggiatorInTheStyleOfAudioProcessor::getNumPrograms() { return arpstyle::kNumArtists; }
int ArpeggiatorInTheStyleOfAudioProcessor::getCurrentProgram()
{
    return juce::jlimit (0, arpstyle::kNumArtists - 1, juce::roundToInt (styleParam->load()));
}
void ArpeggiatorInTheStyleOfAudioProcessor::setCurrentProgram (int index)
{
    applyArtistPreset (index);
}
const juce::String ArpeggiatorInTheStyleOfAudioProcessor::getProgramName (int index)
{
    return juce::String::fromUTF8 (arpstyle::getArtistProfile (index).name);
}
void ArpeggiatorInTheStyleOfAudioProcessor::changeProgramName (int, const juce::String&) {}

void ArpeggiatorInTheStyleOfAudioProcessor::applyArtistPreset (int artistIndex)
{
    const auto& profile = arpstyle::getArtistProfile (artistIndex);

    auto setParamNorm = [this] (const char* id, float plainValue)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
            p->endChangeGesture();
        }
    };

    setParamNorm ("style", static_cast<float> (static_cast<int> (profile.id)));
    setParamNorm ("subdivision", static_cast<float> (static_cast<int> (profile.defaultSubdivision)));
    setParamNorm ("variance", profile.defaultVariance);
    setParamNorm ("gate", profile.defaultGate);
    setParamNorm ("swingRubato", profile.defaultSwingRubato);
    setParamNorm ("octaveSpan", static_cast<float> (profile.defaultOctaves));
}

void ArpeggiatorInTheStyleOfAudioProcessor::setUiChord (const int* notes, int count) noexcept
{
    uint64_t low = 0;
    uint64_t high = 0;
    for (int i = 0; i < count; ++i)
    {
        const int n = notes[i];
        if (n >= 0 && n < 64)       low  |= (uint64_t (1) << n);
        else if (n >= 64 && n < 128) high |= (uint64_t (1) << (n - 64));
    }
    uiNoteMaskLow.store (low, std::memory_order_release);
    uiNoteMaskHigh.store (high, std::memory_order_release);
}

void ArpeggiatorInTheStyleOfAudioProcessor::setUiNoteState (int midiNote, bool isDown) noexcept
{
    if (midiNote < 0 || midiNote >= 128)
        return;

    if (midiNote < 64)
    {
        const uint64_t bit = uint64_t (1) << midiNote;
        if (isDown) uiNoteMaskLow.fetch_or (bit, std::memory_order_acq_rel);
        else        uiNoteMaskLow.fetch_and (~bit, std::memory_order_acq_rel);
    }
    else
    {
        const uint64_t bit = uint64_t (1) << (midiNote - 64);
        if (isDown) uiNoteMaskHigh.fetch_or (bit, std::memory_order_acq_rel);
        else        uiNoteMaskHigh.fetch_and (~bit, std::memory_order_acq_rel);
    }
}

void ArpeggiatorInTheStyleOfAudioProcessor::clearUiNotes() noexcept
{
    uiNoteMaskLow.store (0, std::memory_order_release);
    uiNoteMaskHigh.store (0, std::memory_order_release);
}

int ArpeggiatorInTheStyleOfAudioProcessor::drainTelemetryEvents (NoteTelemetryEvent* dest,
                                                                 int maxEvents,
                                                                 uint32_t& inOutReadCursor) const noexcept
{
    const uint32_t writeCur = telemetryWriteCursor.load (std::memory_order_acquire);
    if (writeCur == inOutReadCursor || maxEvents <= 0)
        return 0;

    // If producer lapped consumer, jump forward cleanly
    if (writeCur - inOutReadCursor > static_cast<uint32_t> (kTelemetryRingSize))
        inOutReadCursor = writeCur - static_cast<uint32_t> (kTelemetryRingSize);

    int copied = 0;
    while (inOutReadCursor != writeCur && copied < maxEvents)
    {
        const uint32_t slot = inOutReadCursor % static_cast<uint32_t> (kTelemetryRingSize);
        dest[copied++] = telemetryRing[slot];
        ++inOutReadCursor;
    }
    return copied;
}

void ArpeggiatorInTheStyleOfAudioProcessor::pushTelemetry (const arpstyle::StepOutput& step) noexcept
{
    const uint32_t writeCur = telemetryWriteCursor.load (std::memory_order_relaxed);
    const uint32_t slot = writeCur % static_cast<uint32_t> (kTelemetryRingSize);
    telemetryRing[slot] = NoteTelemetryEvent {
        step.midiNote,
        step.velocity,
        step.gateRatio,
        step.isRest,
        step.isGhost,
        step.isOrnament,
        step.technique,
        elapsedSeconds
    };
    telemetryWriteCursor.store (writeCur + 1u, std::memory_order_release);
}

void ArpeggiatorInTheStyleOfAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    elapsedSeconds = 0.0;
    samplesUntilNextStep = 0.0;
    wasAnyInputActive = false;
    wasAnyPhysicalHeld = false;
    prevLatchState = false;
    prevStyleIndex = -1;

    physicalHeld.fill (false);
    latchedNotes.fill (false);
    for (auto& n : activeOutNotes) n.active = false;
    for (auto& d : delayedNoteOns) d.active = false;

    engine.reset();
    auditionSynth.prepare (currentSampleRate);
}

void ArpeggiatorInTheStyleOfAudioProcessor::releaseResources()
{
    for (auto& n : activeOutNotes) n.active = false;
    for (auto& d : delayedNoteOns) d.active = false;
    auditionSynth.allNotesOff();
    livePlayingNote.store (-1, std::memory_order_relaxed);
}

bool ArpeggiatorInTheStyleOfAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet().isDisabled()
        && layouts.getMainOutputChannelSet().isDisabled();
}

void ArpeggiatorInTheStyleOfAudioProcessor::flushAllActiveNotes (juce::MidiBuffer& outMidi, int sampleOffset) noexcept
{
    for (auto& d : delayedNoteOns)
        d.active = false;

    for (auto& n : activeOutNotes)
    {
        if (n.active)
        {
            outMidi.addEvent (juce::MidiMessage::noteOff (n.channel, n.noteNumber), sampleOffset);
            auditionSynth.noteOff (n.noteNumber);
            n.active = false;
        }
    }
    livePlayingNote.store (-1, std::memory_order_relaxed);
}

void ArpeggiatorInTheStyleOfAudioProcessor::emitNoteOnAt (juce::MidiBuffer& outMidi,
                                                          int sampleOffset,
                                                          int noteNumber,
                                                          int velocity,
                                                          int gateSamples) noexcept
{
    const int clampedNote = juce::jlimit (0, 127, noteNumber);
    const int clampedVel = juce::jlimit (1, 127, velocity);
    const int clampedGate = juce::jmax (16, gateSamples);

    // Ensure no overlapping noteOn on the same pitch
    ActiveOutNote* freeSlot = nullptr;
    for (auto& n : activeOutNotes)
    {
        if (n.active && n.noteNumber == clampedNote)
        {
            outMidi.addEvent (juce::MidiMessage::noteOff (n.channel, clampedNote), sampleOffset);
            auditionSynth.noteOff (clampedNote);
            n.active = false;
        }
        if (! n.active && freeSlot == nullptr)
            freeSlot = &n;
    }

    outMidi.addEvent (juce::MidiMessage::noteOn (1, clampedNote, static_cast<juce::uint8> (clampedVel)), sampleOffset);
    auditionSynth.noteOn (clampedNote, clampedVel);

    if (freeSlot != nullptr)
    {
        freeSlot->active = true;
        freeSlot->noteNumber = clampedNote;
        freeSlot->channel = 1;
        freeSlot->samplesRemaining = clampedGate;
    }

    livePlayingNote.store (clampedNote, std::memory_order_relaxed);
}

void ArpeggiatorInTheStyleOfAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                          juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numAudioChannels = buffer.getNumChannels();
    lastBlockHadAudioBus.store (numAudioChannels > 0, std::memory_order_relaxed);

    const int styleIdx = juce::jlimit (0, arpstyle::kNumArtists - 1, juce::roundToInt (styleParam->load()));
    const int subdivIdx = juce::jlimit (0, arpstyle::kNumSubdivisions - 1, juce::roundToInt (subdivisionParam->load()));
    const float variance = juce::jlimit (0.0f, 1.0f, varianceParam->load());
    const int octaveSpan = juce::jlimit (1, 3, juce::roundToInt (octaveSpanParam->load()));
    const float gate = juce::jlimit (0.15f, 1.30f, gateParam->load());
    const float swingRubato = juce::jlimit (0.0f, 1.0f, swingRubatoParam->load());
    const float internalTempo = juce::jlimit (40.0f, 220.0f, tempoParam->load());
    const bool wantHostSync = hostSyncParam->load() > 0.5f;
    const bool latchOn = latchParam->load() > 0.5f;
    const bool harmonizeSingle = harmonizeSingleParam->load() > 0.5f;
    const bool auditionOn = auditionParam->load() > 0.5f;

    // Resolve BPM (DAW host playhead if synced & available, else internal dial)
    double activeBpm = static_cast<double> (internalTempo);
    bool isHostSyncedNow = false;
    if (wantHostSync)
    {
        if (auto* playHead = getPlayHead())
        {
            if (auto posInfo = playHead->getPosition())
            {
                if (auto hostBpm = posInfo->getBpm())
                {
                    if (*hostBpm > 20.0 && *hostBpm < 360.0)
                    {
                        activeBpm = *hostBpm;
                        isHostSyncedNow = true;
                    }
                }
            }
        }
    }
    liveBpm.store (static_cast<float> (activeBpm), std::memory_order_relaxed);
    liveHostSynced.store (isHostSyncedNow, std::memory_order_relaxed);

    const double beatsPerStep = arpstyle::kSubdivisions[static_cast<size_t> (subdivIdx)].beatsPerStep;
    const double baseStepSamples = (60.0 / activeBpm) * beatsPerStep * currentSampleRate;

    workingMidi.clear();

    // Parse incoming MIDI events & pass non-note CCs/pitchbend/etc. through
    bool newPhysicalChordOnset = false;
    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            if (! wasAnyPhysicalHeld)
                newPhysicalChordOnset = true;
            physicalHeld[static_cast<size_t> (note)] = true;
            wasAnyPhysicalHeld = true;
        }
        else if (msg.isNoteOff())
        {
            physicalHeld[static_cast<size_t> (msg.getNoteNumber())] = false;
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            physicalHeld.fill (false);
            latchedNotes.fill (false);
            flushAllActiveNotes (workingMidi, metadata.samplePosition);
        }
        else
        {
            workingMidi.addEvent (msg, metadata.samplePosition);
        }
    }

    // Recompute physical held state
    bool anyPhysicalNow = false;
    for (bool held : physicalHeld)
    {
        if (held)
        {
            anyPhysicalNow = true;
            break;
        }
    }
    wasAnyPhysicalHeld = anyPhysicalNow;

    // Handle Latch transitions & chord replacement
    if (latchOn)
    {
        if (! prevLatchState)
        {
            // Latch just turned ON: capture current physical notes
            for (int n = 0; n < 128; ++n)
                latchedNotes[static_cast<size_t> (n)] = physicalHeld[static_cast<size_t> (n)];
        }
        else if (newPhysicalChordOnset)
        {
            // New chord struck after releasing previous keys: replace latch chord
            for (int n = 0; n < 128; ++n)
                latchedNotes[static_cast<size_t> (n)] = physicalHeld[static_cast<size_t> (n)];
        }
        else
        {
            // Add any newly pressed notes within the current chord gesture
            for (int n = 0; n < 128; ++n)
                if (physicalHeld[static_cast<size_t> (n)])
                    latchedNotes[static_cast<size_t> (n)] = true;
        }
    }
    else
    {
        latchedNotes.fill (false);
    }
    prevLatchState = latchOn;

    // Handle UI panic
    if (pendingPanic.exchange (false, std::memory_order_acq_rel))
    {
        physicalHeld.fill (false);
        latchedNotes.fill (false);
        clearUiNotes();
        flushAllActiveNotes (workingMidi, 0);
    }

    // Merge physical / latched notes + UI virtual chord/keyboard notes
    const uint64_t uiLow  = uiNoteMaskLow.load (std::memory_order_acquire);
    const uint64_t uiHigh = uiNoteMaskHigh.load (std::memory_order_acquire);

    std::array<int, arpstyle::NotePool::kMaxBaseNotes> rawNotes {};
    int rawCount = 0;
    uint64_t poolLow = 0;
    uint64_t poolHigh = 0;

    for (int n = 0; n < 128; ++n)
    {
        const bool fromUi = (n < 64) ? ((uiLow & (uint64_t (1) << n)) != 0)
                                     : ((uiHigh & (uint64_t (1) << (n - 64))) != 0);
        const bool active = physicalHeld[static_cast<size_t> (n)]
                         || (latchOn && latchedNotes[static_cast<size_t> (n)])
                         || fromUi;

        if (active)
        {
            if (rawCount < arpstyle::NotePool::kMaxBaseNotes)
                rawNotes[static_cast<size_t> (rawCount++)] = n;

            if (n < 64) poolLow  |= (uint64_t (1) << n);
            else        poolHigh |= (uint64_t (1) << (n - 64));
        }
    }

    activePoolMaskLow.store (poolLow, std::memory_order_relaxed);
    activePoolMaskHigh.store (poolHigh, std::memory_order_relaxed);

    const auto artist = static_cast<arpstyle::ArtistId> (styleIdx);
    if (styleIdx != prevStyleIndex)
    {
        engine.resetPhrase();
        prevStyleIndex = styleIdx;
    }

    arpstyle::StyleArpEngine::buildNotePool (rawNotes.data(), rawCount,
                                             octaveSpan, artist,
                                             variance, harmonizeSingle,
                                             notePool);

    const bool anyInputNow = (notePool.numExpanded > 0);
    if (! anyInputNow)
    {
        if (wasAnyInputActive)
            flushAllActiveNotes (workingMidi, 0);

        samplesUntilNextStep = 0.0;
        wasAnyInputActive = false;
    }
    else
    {
        if (! wasAnyInputActive)
        {
            engine.resetPhrase();
            samplesUntilNextStep = 0.0; // Fire first arpeggio note immediately on chord onset
        }
        wasAnyInputActive = true;
    }

    // Per-sample scheduling & optional Standalone audition audio render
    if (numAudioChannels > 0)
        buffer.clear();

    for (int s = 0; s < numSamples; ++s)
    {
        // 1. Expire any sounding note gates at exact sample s
        bool anyStillSounding = false;
        for (auto& n : activeOutNotes)
        {
            if (n.active)
            {
                --n.samplesRemaining;
                if (n.samplesRemaining <= 0)
                {
                    workingMidi.addEvent (juce::MidiMessage::noteOff (n.channel, n.noteNumber), s);
                    auditionSynth.noteOff (n.noteNumber);
                    n.active = false;
                }
                else
                {
                    anyStillSounding = true;
                }
            }
        }
        if (! anyStillSounding)
            livePlayingNote.store (-1, std::memory_order_relaxed);

        // 2. Fire any swing / behind-the-beat delayed note-ons
        for (auto& d : delayedNoteOns)
        {
            if (d.active)
            {
                if (d.delaySamples <= 0)
                {
                    emitNoteOnAt (workingMidi, s, d.noteNumber, d.velocity, d.gateSamples);
                    d.active = false;
                }
                else
                {
                    --d.delaySamples;
                }
            }
        }

        // 3. Step scheduler
        if (anyInputNow)
        {
            if (samplesUntilNextStep <= 0.0)
            {
                const auto step = engine.generateNextStep (artist, notePool, variance, gate, swingRubato);
                const double stepSamples = juce::jmax (64.0, baseStepSamples * static_cast<double> (step.stepDurationScale));
                const int gateSamples = juce::jmax (32, static_cast<int> (stepSamples * static_cast<double> (step.gateRatio)));
                const int delaySamples = static_cast<int> (stepSamples * static_cast<double> (step.swingOffsetRatio));

                liveTechnique.store (static_cast<int> (step.technique), std::memory_order_relaxed);
                pushTelemetry (step);

                if (! step.isRest)
                {
                    if (delaySamples <= 0)
                    {
                        emitNoteOnAt (workingMidi, s, step.midiNote, step.velocity, gateSamples);
                    }
                    else
                    {
                        for (auto& d : delayedNoteOns)
                        {
                            if (! d.active)
                            {
                                d.active = true;
                                d.noteNumber = step.midiNote;
                                d.velocity = step.velocity;
                                d.gateSamples = gateSamples;
                                d.delaySamples = delaySamples;
                                break;
                            }
                        }
                    }
                }

                samplesUntilNextStep += stepSamples;
            }

            samplesUntilNextStep -= 1.0;
        }

        // 4. Optional Standalone audition render (never runs in Logic Pro MIDI FX where numAudioChannels == 0)
        if (numAudioChannels > 0 && auditionOn)
        {
            float sample = 0.0f;
            auditionSynth.renderSample (sample);
            for (int ch = 0; ch < numAudioChannels; ++ch)
                buffer.setSample (ch, s, sample);
        }

        elapsedSeconds += 1.0 / currentSampleRate;
    }

    midi.swapWith (workingMidi);
}

bool ArpeggiatorInTheStyleOfAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* ArpeggiatorInTheStyleOfAudioProcessor::createEditor()
{
    return new ArpeggiatorInTheStyleOfAudioProcessorEditor (*this);
}

void ArpeggiatorInTheStyleOfAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ArpeggiatorInTheStyleOfAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ArpeggiatorInTheStyleOfAudioProcessor();
}
