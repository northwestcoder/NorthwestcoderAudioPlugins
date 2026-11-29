#include "PluginProcessor.h"
#include "PluginEditor.h"

PitchCraftAudioProcessor::PitchCraftAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      Thread ("PitchCraftAnalyzer"),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    formatManager.registerBasicFormats();

    modeParam          = apvts.getRawParameterValue ("mode");
    rootKeyParam       = apvts.getRawParameterValue ("rootKey");
    scaleParam         = apvts.getRawParameterValue ("scale");
    bpmParam           = apvts.getRawParameterValue ("bpm");
    timeSigNumParam    = apvts.getRawParameterValue ("timeSigNum");
    gridSubdivParam    = apvts.getRawParameterValue ("gridSubdiv");
    retuneSpeedParam   = apvts.getRawParameterValue ("retuneSpeed");
    globalPitchParam   = apvts.getRawParameterValue ("globalPitch");
    globalDriftParam   = apvts.getRawParameterValue ("globalDrift");
    globalVibratoParam = apvts.getRawParameterValue ("globalVibrato");
    globalFormantParam = apvts.getRawParameterValue ("globalFormant");
    mixParam           = apvts.getRawParameterValue ("mix");
    outputGainParam    = apvts.getRawParameterValue ("outputGain");
    hostSyncParam      = apvts.getRawParameterValue ("hostSync");
}

PitchCraftAudioProcessor::~PitchCraftAudioProcessor()
{
    cancelAnalysis.store (true, std::memory_order_relaxed);
    stopThread (3000);
}

juce::AudioProcessorValueTreeState::ParameterLayout PitchCraftAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID ("mode", 1), "Mode", juce::StringArray { "GRID", "LIVE" }, 0));

    juce::StringArray keyChoices;
    for (int i = 0; i < 12; ++i)
        keyChoices.add (pitchcraft::getKeyName (i));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID ("rootKey", 1), "Key", keyChoices, 0));

    juce::StringArray scaleChoices;
    for (int i = 0; i < static_cast<int> (pitchcraft::ScaleType::NumScales); ++i)
        scaleChoices.add (pitchcraft::getScaleName (static_cast<pitchcraft::ScaleType> (i)));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID ("scale", 1), "Scale", scaleChoices, 1)); // Major default

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("bpm", 1), "BPM",
        juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 104.0f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID ("timeSigNum", 1), "Time Sig",
        juce::StringArray { "4/4", "3/4", "6/8", "5/4" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID ("gridSubdiv", 1), "Grid",
        juce::StringArray { "1/1", "1/2", "1/4", "1/8", "1/16", "Off" }, 3)); // 1/8 default

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("retuneSpeed", 1), "Retune Speed",
        juce::NormalisableRange<float> (0.0f, 150.0f, 0.5f, 0.55f), 25.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("globalPitch", 1), "Global Pitch",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.05f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("globalDrift", 1), "Global Drift",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("globalVibrato", 1), "Global Vibrato",
        juce::NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("globalFormant", 1), "Global Formant",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("mix", 1), "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 100.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("outputGain", 1), "Output Gain",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID ("hostSync", 1), "Host Sync", true));

    return { params.begin(), params.end() };
}

const juce::String PitchCraftAudioProcessor::getName() const { return JucePlugin_Name; }
bool PitchCraftAudioProcessor::acceptsMidi() const { return false; }
bool PitchCraftAudioProcessor::producesMidi() const { return false; }
bool PitchCraftAudioProcessor::isMidiEffect() const { return false; }
double PitchCraftAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int PitchCraftAudioProcessor::getNumPrograms() { return 1; }
int PitchCraftAudioProcessor::getCurrentProgram() { return 0; }
void PitchCraftAudioProcessor::setCurrentProgram (int) {}
const juce::String PitchCraftAudioProcessor::getProgramName (int) { return {}; }
void PitchCraftAudioProcessor::changeProgramName (int, const juce::String&) {}

bool PitchCraftAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* PitchCraftAudioProcessor::createEditor() { return new PitchCraftAudioProcessorEditor (*this); }

void PitchCraftAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostSampleRate = std::max (8000.0, sampleRate);
    gridVocoder.prepare (hostSampleRate);
    liveVocoder.prepare (hostSampleRate);
    gridScratchBuffer.setSize (2, std::max (512, samplesPerBlock * 2));
    dryScratchBuffer.setSize (2, std::max (512, samplesPerBlock * 2));
}

void PitchCraftAudioProcessor::releaseResources()
{
    gridVocoder.reset();
    liveVocoder.reset();
}

bool PitchCraftAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    const auto inSet = layouts.getMainInputChannelSet();
    if (! inSet.isDisabled() && inSet != outSet && inSet != juce::AudioChannelSet::mono())
        return false;

    return true;
}

void PitchCraftAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    processBlockHeartbeat.fetch_add (1, std::memory_order_relaxed);

    const int numSamples = buffer.getNumSamples();
    const int numInCh  = getTotalNumInputChannels();
    const int numOutCh = getTotalNumOutputChannels();

    for (int ch = numInCh; ch < numOutCh; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples == 0 || numOutCh == 0)
        return;

    const auto mode = static_cast<EngineMode> (static_cast<int> (modeParam->load (std::memory_order_relaxed)));
    const int rootKey = static_cast<int> (rootKeyParam->load (std::memory_order_relaxed));
    const auto scale = static_cast<pitchcraft::ScaleType> (static_cast<int> (scaleParam->load (std::memory_order_relaxed)));
    const float retuneMs = retuneSpeedParam->load (std::memory_order_relaxed);
    const float globalPitch = globalPitchParam->load (std::memory_order_relaxed);
    const float globalDrift = globalDriftParam->load (std::memory_order_relaxed) * 0.01f;
    const float globalVib = globalVibratoParam->load (std::memory_order_relaxed) * 0.01f;
    const float globalFormant = globalFormantParam->load (std::memory_order_relaxed);
    const float mix = juce::jlimit (0.0f, 1.0f, mixParam->load (std::memory_order_relaxed) * 0.01f);
    const float outGain = juce::Decibels::decibelsToGain (outputGainParam->load (std::memory_order_relaxed));
    const bool hostSync = hostSyncParam->load (std::memory_order_relaxed) > 0.5f;

    // 1) Handle Transfer (live audio capture onto grid)
    if (transferCapturing.load (std::memory_order_acquire))
    {
        const juce::ScopedTryLock sl (transferLock);
        if (sl.isLocked())
        {
            const float* inL = buffer.getReadPointer (0);
            const float* inR = (buffer.getNumChannels() > 1) ? buffer.getReadPointer (1) : inL;
            const size_t maxCap = static_cast<size_t> (hostSampleRate * 600.0); // 10 min safety cap
            if (transferL.size() + static_cast<size_t> (numSamples) < maxCap)
            {
                transferL.insert (transferL.end(), inL, inL + numSamples);
                transferR.insert (transferR.end(), inR, inR + numSamples);
            }
        }
    }

    // Check host playhead for DAW sync
    bool hostIsPlaying = false;
    int64_t hostPosSamples = 0;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            hostIsPlaying = pos->getIsPlaying();
            if (auto ts = pos->getTimeInSamples())
                hostPosSamples = std::max<int64_t> (0, *ts);
        }
    }
    lastHostPlaying.store (hostIsPlaying, std::memory_order_relaxed);

    // Handle pending single-note audition slice
    if (auditionPending.exchange (false, std::memory_order_acq_rel))
    {
        auditionActive = true;
        auditionCursor = auditionStart.load (std::memory_order_relaxed);
        auditionStopAt = auditionEnd.load (std::memory_order_relaxed);
        gridVocoder.reset();
    }

    // Grab current immutable audio + snapshot safely
    std::shared_ptr<const juce::AudioBuffer<float>> audioRef;
    std::shared_ptr<const pitchcraft::EngineSnapshot> snapRef;
    {
        const juce::SpinLock::ScopedLockType lock (stateLock);
        audioRef = activeAudioBuffer;
        snapRef  = activeSnapshot;
    }

    if (mode == EngineMode::Live)
    {
        // Keep dry copy for Mix blend
        if (dryScratchBuffer.getNumSamples() < numSamples)
            dryScratchBuffer.setSize (2, numSamples, false, false, true);

        for (int ch = 0; ch < std::min (2, buffer.getNumChannels()); ++ch)
            dryScratchBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        liveVocoder.processLiveBlock (buffer, numSamples, rootKey, scale,
                                      retuneMs, globalPitch, globalDrift, globalVib, globalFormant);

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            float* dst = buffer.getWritePointer (ch);
            const float* dry = dryScratchBuffer.getReadPointer (std::min (ch, 1));
            for (int i = 0; i < numSamples; ++i)
                dst[i] = (dry[i] * (1.0f - mix) + dst[i] * mix) * outGain;
        }

        // Push live trail telemetry every ~256 samples
        liveTrailCounter += numSamples;
        if (liveTrailCounter >= 256)
        {
            liveTrailCounter = 0;
            const int wp = liveTrailWritePos.load (std::memory_order_relaxed);
            liveTrail[static_cast<size_t> (wp % kLiveTrailSize)] = {
                liveVocoder.getLiveDetectedMidi(),
                liveVocoder.getLiveCorrectedMidi(),
                liveVocoder.isLiveVoiced()
            };
            liveTrailWritePos.store (wp + 1, std::memory_order_release);
        }
        return;
    }

    // --- GRID Mode ---
    if (! audioRef || ! snapRef)
        return;

    if (gridScratchBuffer.getNumSamples() < numSamples)
        gridScratchBuffer.setSize (2, numSamples, false, false, true);
    gridScratchBuffer.clear (0, numSamples);

    const bool intPlaying = internalPlaying.load (std::memory_order_relaxed);
    const bool syncActive = hostSync && hostIsPlaying;

    if (syncActive && ! wasHostPlaying)
    {
        playheadSample.store (hostPosSamples, std::memory_order_relaxed);
        gridVocoder.reset();
    }
    wasHostPlaying = syncActive;

    const int64_t totalEdit = std::max<int64_t> (1, snapRef->timeMap.empty() ? snapRef->totalSamples : snapRef->timeMap.back().editEnd);

    if (auditionActive)
    {
        gridVocoder.renderGridBlock (*audioRef, *snapRef, auditionCursor,
                                     false, 0, totalEdit,
                                     globalPitch, globalDrift, globalVib, globalFormant,
                                     gridScratchBuffer, numSamples);

        if (auditionCursor >= auditionStopAt)
            auditionActive = false;
    }
    else if (syncActive || intPlaying)
    {
        int64_t cursor = syncActive ? hostPosSamples : playheadSample.load (std::memory_order_relaxed);

        // If cursor jumped significantly (e.g. user scrubbed), reset vocoder state
        const bool loopOn = (! syncActive) && loopEnabled.load (std::memory_order_relaxed);
        const int64_t lStart = loopStartSample.load (std::memory_order_relaxed);
        const int64_t lEnd   = loopEndSample.load (std::memory_order_relaxed);

        gridVocoder.renderGridBlock (*audioRef, *snapRef, cursor,
                                     loopOn, lStart, lEnd,
                                     globalPitch, globalDrift, globalVib, globalFormant,
                                     gridScratchBuffer, numSamples);

        if (! syncActive)
        {
            if (! loopOn && cursor >= totalEdit)
            {
                cursor = 0;
                internalPlaying.store (false, std::memory_order_relaxed);
                gridVocoder.reset();
            }
            playheadSample.store (cursor, std::memory_order_relaxed);
        }
        else
        {
            playheadSample.store (cursor, std::memory_order_relaxed);
        }
    }
    else
    {
        // Transport paused in GRID mode: pass input through quietly or stay silent if no live input
        return;
    }

    // Mix Grid output into buffer (replace or blend with input if mix < 1)
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* dst = buffer.getWritePointer (ch);
        const float* wet = gridScratchBuffer.getReadPointer (std::min (ch, 1));
        for (int i = 0; i < numSamples; ++i)
            dst[i] = (dst[i] * (1.0f - mix) + wet[i] * mix) * outGain;
    }
}

bool PitchCraftAudioProcessor::loadAudioFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (! reader || reader->lengthInSamples <= 0)
        return false;

    const int numSamples = static_cast<int> (std::min<int64_t> (reader->lengthInSamples, 48000LL * 600LL));
    const int numCh = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));

    auto buf = std::make_shared<juce::AudioBuffer<float>> (numCh, numSamples);
    reader->read (buf.get(), 0, numSamples, 0, true, numCh > 1);

    // Stop any previous analysis
    cancelAnalysis.store (true, std::memory_order_relaxed);
    stopThread (3000);
    cancelAnalysis.store (false, std::memory_order_relaxed);

    {
        const juce::ScopedLock sl (pendingLock);
        pendingBuffer = buf;
        pendingSampleRate = reader->sampleRate > 0 ? reader->sampleRate : 48000.0;
        pendingName = file.getFileNameWithoutExtension();
        pendingFile = file;
    }

    analyzing.store (true, std::memory_order_release);
    analysisProgress.store (0.0f, std::memory_order_relaxed);
    startThread (juce::Thread::Priority::normal);
    return true;
}

juce::File PitchCraftAudioProcessor::findDefaultSampleFile() const
{
    const juce::String targetName = "RWAV Vocal COmping - RWAV Vocal Comp Lower Octave.wav";
    std::vector<juce::File> searchDirs;
    searchDirs.push_back (juce::File::getCurrentWorkingDirectory());
    searchDirs.push_back (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory());

    // Also walk up from executable (e.g. build/plugins/PitchCraft/.../PitchCraft.app/Contents/MacOS)
    auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    for (int i = 0; i < 8; ++i)
    {
        searchDirs.push_back (dir);
        dir = dir.getParentDirectory();
    }

    for (const auto& d : searchDirs)
    {
        auto cand = d.getChildFile (targetName);
        if (cand.existsAsFile())
            return cand;
    }
    return {};
}

void PitchCraftAudioProcessor::run()
{
    std::shared_ptr<juce::AudioBuffer<float>> buf;
    double sr = 48000.0;
    juce::String name;
    juce::File file;
    {
        const juce::ScopedLock sl (pendingLock);
        buf = pendingBuffer;
        sr = pendingSampleRate;
        name = pendingName;
        file = pendingFile;
    }

    if (! buf)
    {
        analyzing.store (false, std::memory_order_release);
        return;
    }

    auto res = pitchcraft::AudioAnalyzer::analyzeAudioBuffer (*buf, sr, &analysisProgress, &cancelAnalysis);
    if (! cancelAnalysis.load (std::memory_order_relaxed) && ! threadShouldExit())
    {
        juce::MessageManager::callAsync ([this, buf, sr, name, file, analysisRes = std::move (res)] () mutable
        {
            publishAudioAndSnapshot (buf, sr, name, file, analysisRes);
            analyzing.store (false, std::memory_order_release);
        });
    }
    else
    {
        analyzing.store (false, std::memory_order_release);
    }
}

void PitchCraftAudioProcessor::publishAudioAndSnapshot (std::shared_ptr<const juce::AudioBuffer<float>> buf,
                                                        double sr,
                                                        const juce::String& name,
                                                        const juce::File& file,
                                                        const pitchcraft::AudioAnalyzer::Result& res)
{
    project.setAnalysis (sr, res.hopSize, res.totalSamples, res.frames, res.notes);
    auto snap = project.createSnapshot();
    buildWaveformPeaks (*buf);

    {
        const juce::SpinLock::ScopedLockType lock (stateLock);
        activeAudioBuffer = std::move (buf);
        activeSnapshot = std::move (snap);
        loadedFile = file;
        loadedFileName = name;
        lastDetectedKey = res.detectedKey;
    }

    int64_t initialPlayhead = 0;
    if (! res.notes.empty())
    {
        const int64_t firstNoteStart = res.notes.front().editStartSample;
        if (firstNoteStart > static_cast<int64_t> (1.5 * sr))
            initialPlayhead = std::max<int64_t> (0, firstNoteStart - static_cast<int64_t> (0.35 * sr));
    }

    sourceSampleRate.store (sr, std::memory_order_relaxed);
    playheadSample.store (initialPlayhead, std::memory_order_relaxed);
    loopStartSample.store (0, std::memory_order_relaxed);
    loopEndSample.store (res.totalSamples, std::memory_order_relaxed);
    gridVocoder.prepare (hostSampleRate > 0 ? hostSampleRate : sr);
    sourceRevision.fetch_add (1, std::memory_order_acq_rel);
}

void PitchCraftAudioProcessor::buildWaveformPeaks (const juce::AudioBuffer<float>& buf)
{
    constexpr int kNumBuckets = 1024;
    std::vector<float> peaks (kNumBuckets, 0.0f);
    const int total = buf.getNumSamples();
    const int numCh = buf.getNumChannels();
    if (total > 0 && numCh > 0)
    {
        for (int b = 0; b < kNumBuckets; ++b)
        {
            const int s0 = static_cast<int> ((static_cast<int64_t> (b) * total) / kNumBuckets);
            const int s1 = std::max (s0 + 1, static_cast<int> ((static_cast<int64_t> (b + 1) * total) / kNumBuckets));
            const int step = std::max (1, (s1 - s0) / 64);
            float mx = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float* p = buf.getReadPointer (ch);
                for (int s = s0; s < s1; s += step)
                    mx = std::max (mx, std::abs (p[s]));
            }
            peaks[static_cast<size_t> (b)] = mx;
        }
    }
    const juce::SpinLock::ScopedLockType lock (stateLock);
    waveformPeaks = std::move (peaks);
}

void PitchCraftAudioProcessor::startTransferCapture()
{
    {
        const juce::ScopedLock sl (transferLock);
        transferL.clear();
        transferR.clear();
        transferL.reserve (static_cast<size_t> (hostSampleRate * 30.0));
        transferR.reserve (static_cast<size_t> (hostSampleRate * 30.0));
    }
    transferCapturing.store (true, std::memory_order_release);
}

void PitchCraftAudioProcessor::stopTransferCaptureAndAnalyze()
{
    transferCapturing.store (false, std::memory_order_release);

    std::shared_ptr<juce::AudioBuffer<float>> buf;
    {
        const juce::ScopedLock sl (transferLock);
        const int n = static_cast<int> (transferL.size());
        if (n < 2048)
            return;

        buf = std::make_shared<juce::AudioBuffer<float>> (2, n);
        std::copy (transferL.begin(), transferL.end(), buf->getWritePointer (0));
        std::copy (transferR.begin(), transferR.end(), buf->getWritePointer (1));
        transferL.clear();
        transferR.clear();
    }

    cancelAnalysis.store (true, std::memory_order_relaxed);
    stopThread (3000);
    cancelAnalysis.store (false, std::memory_order_relaxed);

    {
        const juce::ScopedLock sl (pendingLock);
        pendingBuffer = buf;
        pendingSampleRate = hostSampleRate;
        pendingName = "Transferred Audio";
        pendingFile = juce::File();
    }

    analyzing.store (true, std::memory_order_release);
    analysisProgress.store (0.0f, std::memory_order_relaxed);
    startThread (juce::Thread::Priority::normal);
}

bool PitchCraftAudioProcessor::exportRenderedWav (const juce::File& destFile)
{
    std::shared_ptr<const juce::AudioBuffer<float>> audioRef;
    std::shared_ptr<const pitchcraft::EngineSnapshot> snapRef;
    {
        const juce::SpinLock::ScopedLockType lock (stateLock);
        audioRef = activeAudioBuffer;
        snapRef  = activeSnapshot;
    }

    if (! audioRef || ! snapRef || snapRef->totalSamples <= 0)
        return false;

    const double sr = sourceSampleRate.load (std::memory_order_relaxed);
    const int64_t totalOut = snapRef->timeMap.empty() ? snapRef->totalSamples : snapRef->timeMap.back().editEnd;
    const float globalPitch = globalPitchParam->load (std::memory_order_relaxed);
    const float globalDrift = globalDriftParam->load (std::memory_order_relaxed) * 0.01f;
    const float globalVib = globalVibratoParam->load (std::memory_order_relaxed) * 0.01f;
    const float globalFormant = globalFormantParam->load (std::memory_order_relaxed);
    const float outGain = juce::Decibels::decibelsToGain (outputGainParam->load (std::memory_order_relaxed));

    juce::WavAudioFormat wavFormat;
    destFile.deleteFile();
    std::unique_ptr<juce::OutputStream> outStream (destFile.createOutputStream());
    if (! outStream)
        return false;

    auto writer = wavFormat.createWriterFor (outStream,
                                             juce::AudioFormatWriterOptions()
                                                 .withSampleRate (sr)
                                                 .withNumChannels (2)
                                                 .withBitsPerSample (24));
    if (! writer)
        return false;

    pitchcraft::PhaseVocoderEngine offlineEngine;
    offlineEngine.prepare (sr);

    constexpr int kBlock = 1024;
    juce::AudioBuffer<float> blockBuf (2, kBlock);
    int64_t cursor = 0;

    while (cursor < totalOut)
    {
        const int todo = static_cast<int> (std::min<int64_t> (kBlock, totalOut - cursor));
        blockBuf.clear();
        offlineEngine.renderGridBlock (*audioRef, *snapRef, cursor,
                                       false, 0, totalOut,
                                       globalPitch, globalDrift, globalVib, globalFormant,
                                       blockBuf, todo);
        blockBuf.applyGain (0, todo, outGain);
        writer->writeFromAudioSampleBuffer (blockBuf, 0, todo);
    }

    return true;
}

void PitchCraftAudioProcessor::commitProjectChanges()
{
    auto snap = project.createSnapshot();
    const juce::SpinLock::ScopedLockType lock (stateLock);
    activeSnapshot = std::move (snap);
}

void PitchCraftAudioProcessor::snapAllToSelectedScale (bool selectedOnly)
{
    const int root = static_cast<int> (rootKeyParam->load (std::memory_order_relaxed));
    const auto sc = static_cast<pitchcraft::ScaleType> (static_cast<int> (scaleParam->load (std::memory_order_relaxed)));
    project.snapNotesToScale (root, sc, 1.0f, selectedOnly);
    commitProjectChanges();
}

void PitchCraftAudioProcessor::tightenPitchDrift (float targetDriftScale, bool selectedOnly)
{
    project.tightenPitchDrift (targetDriftScale, selectedOnly);
    commitProjectChanges();
}

void PitchCraftAudioProcessor::removeAllVibrato (bool selectedOnly)
{
    project.removeAllVibrato (selectedOnly);
    commitProjectChanges();
}

void PitchCraftAudioProcessor::quantizeTimingToGrid (int gridSubdiv, bool selectedOnly)
{
    const float bpm = bpmParam->load (std::memory_order_relaxed);
    project.quantizeTiming (static_cast<double> (bpm), gridSubdiv, 1.0f, selectedOnly);
    commitProjectChanges();
}

void PitchCraftAudioProcessor::autoDetectAndApplyKey()
{
    const auto detected = project.detectKey();
    if (auto* pKey = apvts.getParameter ("rootKey"))
        pKey->setValueNotifyingHost (pKey->convertTo0to1 (static_cast<float> (detected.rootKey)));
    if (auto* pScale = apvts.getParameter ("scale"))
        pScale->setValueNotifyingHost (pScale->convertTo0to1 (static_cast<float> (static_cast<int> (detected.scale))));
}

void PitchCraftAudioProcessor::togglePlay()
{
    setPlaying (! internalPlaying.load (std::memory_order_relaxed));
}

void PitchCraftAudioProcessor::setPlaying (bool shouldPlay)
{
    if (shouldPlay && ! hasLoadedAudio())
        return;
    if (shouldPlay)
        gridVocoder.reset();
    internalPlaying.store (shouldPlay, std::memory_order_relaxed);
}

void PitchCraftAudioProcessor::stopAndRewind()
{
    internalPlaying.store (false, std::memory_order_relaxed);
    playheadSample.store (0, std::memory_order_relaxed);
    gridVocoder.reset();
}

void PitchCraftAudioProcessor::seekToFirstNote()
{
    int64_t target = 0;
    if (! project.notes.empty())
    {
        const double sr = std::max (1.0, sourceSampleRate.load (std::memory_order_relaxed));
        target = std::max<int64_t> (0, project.notes.front().editStartSample - static_cast<int64_t> (0.35 * sr));
    }
    seekToSample (target);
}

void PitchCraftAudioProcessor::seekToSample (int64_t samplePos)
{
    const int64_t total = std::max<int64_t> (1, getTotalEditSamples());
    playheadSample.store (juce::jlimit<int64_t> (0, total - 1, samplePos), std::memory_order_relaxed);
    gridVocoder.reset();
}

void PitchCraftAudioProcessor::setLoopRangeSamples (int64_t startSample, int64_t endSample) noexcept
{
    const int64_t total = std::max<int64_t> (1, getTotalEditSamples());
    const int64_t s = juce::jlimit<int64_t> (0, total, std::min (startSample, endSample));
    const int64_t e = juce::jlimit<int64_t> (0, total, std::max (startSample, endSample));
    loopStartSample.store (s, std::memory_order_relaxed);
    loopEndSample.store (e, std::memory_order_relaxed);
}

void PitchCraftAudioProcessor::triggerAuditionSlice (int64_t editStartSample, int64_t editEndSample)
{
    if (internalPlaying.load (std::memory_order_relaxed))
        return;
    const int64_t sr = static_cast<int64_t> (sourceSampleRate.load (std::memory_order_relaxed));
    const int64_t maxDur = std::max<int64_t> (sr / 4, std::min<int64_t> (editEndSample - editStartSample, sr * 2));
    auditionStart.store (std::max<int64_t> (0, editStartSample), std::memory_order_relaxed);
    auditionEnd.store (std::max<int64_t> (1, editStartSample + maxDur), std::memory_order_relaxed);
    auditionPending.store (true, std::memory_order_release);
}

bool PitchCraftAudioProcessor::hasLoadedAudio() const noexcept
{
    const juce::SpinLock::ScopedLockType lock (stateLock);
    return activeAudioBuffer != nullptr && activeSnapshot != nullptr;
}

juce::String PitchCraftAudioProcessor::getLoadedFileName() const
{
    const juce::SpinLock::ScopedLockType lock (stateLock);
    return loadedFileName;
}

int64_t PitchCraftAudioProcessor::getTotalEditSamples() const noexcept
{
    const juce::SpinLock::ScopedLockType lock (stateLock);
    if (! activeSnapshot)
        return 0;
    if (! activeSnapshot->timeMap.empty())
        return activeSnapshot->timeMap.back().editEnd;
    return activeSnapshot->totalSamples;
}

std::vector<float> PitchCraftAudioProcessor::getWaveformPeaks() const
{
    const juce::SpinLock::ScopedLockType lock (stateLock);
    return waveformPeaks;
}

pitchcraft::KeyDetectionResult PitchCraftAudioProcessor::getDetectedKey() const noexcept
{
    const juce::SpinLock::ScopedLockType lock (stateLock);
    return lastDetectedKey;
}

std::vector<PitchCraftAudioProcessor::LiveTrailPoint> PitchCraftAudioProcessor::getLiveTrailSnapshot() const
{
    std::vector<LiveTrailPoint> out;
    out.reserve (kLiveTrailSize);
    const int wp = liveTrailWritePos.load (std::memory_order_acquire);
    const int start = std::max (0, wp - kLiveTrailSize);
    for (int i = start; i < wp; ++i)
        out.push_back (liveTrail[static_cast<size_t> (i % kLiveTrailSize)]);
    return out;
}

void PitchCraftAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::File f;
    {
        const juce::SpinLock::ScopedLockType lock (stateLock);
        f = loadedFile;
    }
    if (f.existsAsFile())
        state.setProperty ("loadedFilePath", f.getFullPathName(), nullptr);

    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void PitchCraftAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState && xmlState->hasTagName (apvts.state.getType()))
    {
        auto vt = juce::ValueTree::fromXml (*xmlState);
        const auto filePath = vt.getProperty ("loadedFilePath").toString();
        apvts.replaceState (vt);
        if (filePath.isNotEmpty())
        {
            juce::File f (filePath);
            if (f.existsAsFile())
                loadAudioFile (f);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PitchCraftAudioProcessor();
}
