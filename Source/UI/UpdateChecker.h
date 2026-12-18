#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

namespace vox
{

// Non-blocking GitHub Release Update Sniffer:
// Queries https://api.github.com/repos/honkamies/voxlock/releases/latest on a background thread
// using native OS HTTPS (WinINet on Windows, NSURLSession on macOS). Fails silently if offline.
class UpdateChecker : private juce::Thread
{
public:
    enum class Status : int
    {
        Idle = 0,
        Checking = 1,
        UpToDate = 2,
        UpdateAvailable = 3,
        Offline = 4
    };

    explicit UpdateChecker(juce::String currentVer = "2.0.0",
                           juce::String apiUrl = "https://api.github.com/repos/honkamies/voxlock/releases/latest")
        : juce::Thread("VoxLockUpdateSniffer"),
          currentVersion(std::move(currentVer)),
          releasesApiUrl(std::move(apiUrl))
    {
    }

    ~UpdateChecker() override
    {
        signalThreadShouldExit();
        stopThread(1500);
    }

    void checkAsync()
    {
        if (isThreadRunning())
            return;
        status.store(static_cast<int>(Status::Checking), std::memory_order_relaxed);
        startThread(juce::Thread::Priority::low);
    }

    Status getStatus() const noexcept
    {
        return static_cast<Status>(status.load(std::memory_order_acquire));
    }

    juce::String getCurrentVersion() const { return currentVersion; }

    juce::String getLatestTag() const
    {
        const juce::ScopedLock sl(lock);
        return latestTag;
    }

    juce::String getReleaseUrl() const
    {
        const juce::ScopedLock sl(lock);
        return releaseUrl;
    }

    static std::array<int, 3> parseSemVer(const juce::String& raw)
    {
        auto s = raw.trim();
        if (s.startsWithIgnoreCase("v"))
            s = s.substring(1);

        const int dash = s.indexOfChar('-');
        if (dash >= 0)
            s = s.substring(0, dash);

        juce::StringArray parts;
        parts.addTokens(s, ".", "");
        std::array<int, 3> v { 0, 0, 0 };
        for (int i = 0; i < juce::jmin(3, parts.size()); ++i)
            v[static_cast<size_t>(i)] = parts[i].getIntValue();
        return v;
    }

    static bool isNewerVersion(const juce::String& remoteTag, const juce::String& localVersion)
    {
        const auto r = parseSemVer(remoteTag);
        const auto l = parseSemVer(localVersion);
        if (r[0] != l[0]) return r[0] > l[0];
        if (r[1] != l[1]) return r[1] > l[1];
        return r[2] > l[2];
    }

private:
    void run() override
    {
        for (int i = 0; i < 8 && !threadShouldExit(); ++i)
            juce::Thread::sleep(100);

        if (threadShouldExit())
            return;

        juce::URL url(releasesApiUrl);
        auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(4500)
            .withExtraHeaders("User-Agent: VoxLock-Plugin/" + currentVersion + "\r\nAccept: application/vnd.github+json\r\n");

        std::unique_ptr<juce::InputStream> stream(url.createInputStream(options));
        if (threadShouldExit())
            return;

        if (stream == nullptr)
        {
            status.store(static_cast<int>(Status::Offline), std::memory_order_release);
            return;
        }

        const juce::String body = stream->readEntireStreamAsString();
        if (threadShouldExit() || body.isEmpty())
        {
            status.store(static_cast<int>(Status::Offline), std::memory_order_release);
            return;
        }

        const auto parsed = juce::JSON::parse(body);
        if (!parsed.isObject())
        {
            status.store(static_cast<int>(Status::Offline), std::memory_order_release);
            return;
        }

        const juce::String tag = parsed.getProperty("tag_name", "").toString().trim();
        const juce::String htmlUrl = parsed.getProperty("html_url", "https://github.com/honkamies/voxlock/releases").toString().trim();

        if (tag.isEmpty())
        {
            status.store(static_cast<int>(Status::Offline), std::memory_order_release);
            return;
        }

        {
            const juce::ScopedLock sl(lock);
            latestTag = tag;
            releaseUrl = htmlUrl;
        }

        if (isNewerVersion(tag, currentVersion))
            status.store(static_cast<int>(Status::UpdateAvailable), std::memory_order_release);
        else
            status.store(static_cast<int>(Status::UpToDate), std::memory_order_release);
    }

    juce::String currentVersion;
    juce::String releasesApiUrl;

    mutable juce::CriticalSection lock;
    juce::String latestTag;
    juce::String releaseUrl { "https://github.com/honkamies/voxlock/releases" };

    std::atomic<int> status { static_cast<int>(Status::Idle) };
};

} // namespace vox
