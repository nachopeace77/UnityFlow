// UnityFlow - Peace Audio Labs
// Update notice (same system as Peace Monitor): asks GitHub anonymously which is the latest
// published release and, if it is newer than this build, the editor shows a "new version" link
// that downloads the installer for this OS. Runs on a background thread owned by the editor and
// stopped when the editor closes (nothing static that would outlive the plugin window).
#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>

namespace updates
{
inline constexpr const char* latestReleaseApi = "https://api.github.com/repos/nachopeace77/unityflow-releases/releases/latest";
inline constexpr const char* releasesPage     = "https://github.com/nachopeace77/unityflow-releases/releases/latest";
inline constexpr const char* assetPrefix      = "UnityFlow-";

struct Info
{
    bool ok = false;          // the check completed
    bool newer = false;       // latest > this build
    juce::String latest;      // e.g. "2.0.4"
    juce::String url;         // installer for this OS, or the release page
};

/** Compares "1.10.2" style versions (a leading 'v' is ignored). Returns <0, 0 or >0. */
inline int compareVersions (juce::String a, juce::String b)
{
    a = a.trim().trimCharactersAtStart ("vV");
    b = b.trim().trimCharactersAtStart ("vV");
    auto ta = juce::StringArray::fromTokens (a, ".", {});
    auto tb = juce::StringArray::fromTokens (b, ".", {});
    for (int i = 0; i < juce::jmax (ta.size(), tb.size()); ++i)
    {
        const int x = i < ta.size() ? ta[i].getIntValue() : 0;
        const int y = i < tb.size() ? tb[i].getIntValue() : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

/** File name ending of the installer for the platform this build runs on. */
inline juce::String installerSuffix()
{
   #if JUCE_MAC
    return "-macOS-Installer.pkg";
   #elif JUCE_WINDOWS
    return "-Windows-Installer.exe";
   #else
    return {};
   #endif
}

/** "UnityFlow-2.0.4-Windows-Installer.exe" -> "2.0.4" (empty if it is not an installer). */
inline juce::String versionFromAsset (const juce::String& name)
{
    for (auto suffix : { "-Windows-Installer.exe", "-macOS-Installer.pkg" })
        if (name.startsWith (assetPrefix) && name.endsWithIgnoreCase (suffix))
            return name.substring ((int) std::strlen (assetPrefix), name.length() - (int) std::strlen (suffix));
    return {};
}

/** "v2.0.7" -> "2.0.7"; empty unless it looks like a version (digits and dots). */
inline juce::String versionFromTag (juce::String tag)
{
    tag = tag.trim().trimCharactersAtStart ("vV");
    if (tag.isEmpty() || ! tag.containsOnly ("0123456789.") || ! tag.containsChar ('.'))
        return {};
    return tag;
}

class Checker final : private juce::Thread
{
public:
    Checker() : juce::Thread ("UnityFlow update check") {}
    ~Checker() override { stop(); }

    /** Starts a check; the callback is called later on the message thread. */
    void check (std::function<void (Info)> onDone)
    {
        if (isThreadRunning()) return;
        callback = std::move (onDone);
        startThread (juce::Thread::Priority::low);
    }

    void stop() { stopThread (6000); }

private:
    void run() override
    {
        Info info;
        const juce::String headers = juce::String ("Accept: application/vnd.github+json\r\nUser-Agent: UnityFlow/")
                                     + JucePlugin_VersionString;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs (4000)
                           .withExtraHeaders (headers);

        if (auto stream = juce::URL (latestReleaseApi).createInputStream (options))
        {
            const auto text = stream->readEntireStreamAsString();
            if (threadShouldExit()) return;

            const auto json = juce::JSON::parse (text);
            info.url = json.getProperty ("html_url", releasesPage).toString();

            // The release tag is the version ("v2.0.7") and the installers keep fixed names
            // ("UnityFlow-Windows-Installer.exe"), so the download links never change.
            // Older releases had a build-number tag and the version in the installer's name.
            juce::String version = versionFromTag (json.getProperty ("tag_name", {}).toString());
            const auto suffix = installerSuffix();
            if (auto* assets = json.getProperty ("assets", {}).getArray())
                for (auto& a : *assets)
                {
                    const auto name = a.getProperty ("name", {}).toString();
                    if (! (name.startsWith (assetPrefix) && suffix.isNotEmpty() && name.endsWithIgnoreCase (suffix)))
                        continue;
                    info.url = a.getProperty ("browser_download_url", info.url).toString();
                    if (const auto v = versionFromAsset (name); v.isNotEmpty() && versionFromTag (v).isNotEmpty())
                        version = v;
                }

            if (version.isNotEmpty())
            {
                info.ok = true;
                info.latest = version;
                info.newer = compareVersions (version, JucePlugin_VersionString) > 0;
            }
        }

        if (threadShouldExit()) return;
        juce::MessageManager::callAsync ([cb = callback, info] { if (cb) cb (info); });
    }

    std::function<void (Info)> callback;
};
} // namespace updates
