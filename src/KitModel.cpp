#include "KitModel.h"

namespace
{
    constexpr size_t maxUndo = 200;
    constexpr double maxSeconds = 60.0;
}

KitModel::KitModel (SequencerEngine& e) : engine (e), kit (dko::Kit::makeDefault())
{
    formats.registerBasicFormats();
    publish();
}

KitModel::~KitModel()
{
    alive->store (false);
    loader.removeAllJobs (true, 5000);
}

void KitModel::edit (const std::function<void (dko::Kit&)>& f)
{
    beginGesture();
    editQuiet (f);
}

void KitModel::beginGesture()
{
    undoStack.push_back (kit);
    if (undoStack.size() > maxUndo)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void KitModel::editQuiet (const std::function<void (dko::Kit&)>& f)
{
    f (kit);
    publish();
}

void KitModel::replace (const dko::Kit& k, bool undoable)
{
    if (undoable)
        beginGesture();
    kit = k;
    if (kit.patterns.empty())
        kit = dko::Kit::makeDefault();
    selectedTrack = juce::jlimit (0, juce::jmax (0, (int) kit.tracks.size() - 1), selectedTrack);
    publish();
}

bool KitModel::undo()
{
    if (undoStack.empty())
        return false;
    redoStack.push_back (kit);
    kit = undoStack.back();
    undoStack.pop_back();
    selectedTrack = juce::jlimit (0, juce::jmax (0, (int) kit.tracks.size() - 1), selectedTrack);
    publish();
    return true;
}

bool KitModel::redo()
{
    if (redoStack.empty())
        return false;
    undoStack.push_back (kit);
    kit = redoStack.back();
    redoStack.pop_back();
    selectedTrack = juce::jlimit (0, juce::jmax (0, (int) kit.tracks.size() - 1), selectedTrack);
    publish();
    return true;
}

void KitModel::selectTrack (int index)
{
    index = juce::jlimit (0, juce::jmax (0, (int) kit.tracks.size() - 1), index);
    if (index != selectedTrack)
    {
        selectedTrack = index;
        sendChangeMessage();
    }
}

std::shared_ptr<const SampleData> KitModel::sampleOf (const juce::String& path) const
{
    const auto it = samples.find (path);
    return it != samples.end() ? it->second : nullptr;
}

void KitModel::publish()
{
    auto snap = std::make_shared<EngineSnapshot>();
    snap->kit = kit;

    for (auto& t : kit.tracks)
    {
        snap->anySolo = snap->anySolo || t.solo;
        auto s = sampleOf (t.sample);
        if (s == nullptr && t.sample.isNotEmpty())
            requestSample (t.sample);
        snap->samples.push_back (std::move (s));

        std::vector<std::shared_ptr<const SampleData>> layers;
        for (auto& l : t.layers)
        {
            auto ls = sampleOf (l.sample);
            if (ls == nullptr && l.sample.isNotEmpty())
                requestSample (l.sample);
            layers.push_back (std::move (ls));
        }
        snap->layerSamples.push_back (std::move (layers));
    }

    engine.setSnapshot (std::move (snap));
    sendChangeMessage();
}

void KitModel::requestSample (const juce::String& path)
{
    if (loading.count (path) > 0 || failed.count (path) > 0)
        return;

    loading.insert (path);
    auto flag = alive;

    loader.addJob ([this, flag, path]
    {
        auto data = std::make_shared<SampleData>();
        bool ok = false;

        if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (juce::File (path)) })
        {
            const auto length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxSeconds));
            const auto channels = (int) juce::jlimit (1u, 2u, reader->numChannels);

            if (length > 1)
            {
                data->rate = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;
                data->forward.setSize (channels, length + 1);
                data->forward.clear();
                reader->read (&data->forward, 0, length, 0, true, channels > 1);
                data->reversed.makeCopyOf (data->forward);
                for (int ch = 0; ch < channels; ++ch)
                    std::reverse (data->reversed.getWritePointer (ch), data->reversed.getWritePointer (ch) + length);
                ok = true;
            }
        }

        juce::MessageManager::callAsync ([this, flag, path, ok, data]
        {
            if (! flag->load())
                return;
            loading.erase (path);
            if (! ok)
            {
                failed.insert (path);
                sendChangeMessage();
                return;
            }
            samples[path] = data;
            publish();
        });
    });
}
