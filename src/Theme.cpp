#include "Theme.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace surface
{

juce::String appVersionString()
{
   #ifdef JUCE_APPLICATION_VERSION_STRING
    return juce::String (JUCE_APPLICATION_VERSION_STRING);
   #else
    return "1.0.0";
   #endif
}

namespace Theme
{

namespace
{
struct RoleTable
{
    juce::Colour light[numRoles];
    juce::Colour dark[numRoles];
};

juce::uint32 makeRGB (juce::uint32 v) { return 0xff000000u | v; }

RoleTable defaults()
{
    return RoleTable
    {{
        juce::Colour (makeRGB (0xC2410C)),   // Primary: deep burnt orange
        juce::Colour (makeRGB (0xDCE3EB)),   // Secondary
        juce::Colour (makeRGB (0xD97706)),   // Tertiary
        juce::Colour (makeRGB (0xE9EEF4)),   // Background
        juce::Colour (makeRGB (0xF8FAFC)),   // Surface
        juce::Colour (makeRGB (0xD7E0E9)),   // Border
        juce::Colour (makeRGB (0x18222D)),   // Text
        juce::Colour (makeRGB (0x66737F)),   // Muted
        juce::Colour (makeRGB (0x16A34A)),   // Success
        juce::Colour (makeRGB (0xD97706)),   // Warning
        juce::Colour (makeRGB (0xDC2626))    // Danger
    }, {
        juce::Colour (makeRGB (0xFF9F43)),   // Primary: orange
        juce::Colour (makeRGB (0x2C343E)),   // Secondary
        juce::Colour (makeRGB (0xFFCB6B)),   // Tertiary
        juce::Colour (makeRGB (0x15181D)),   // Background
        juce::Colour (makeRGB (0x232A32)),   // Surface
        juce::Colour (makeRGB (0x2E3640)),   // Border
        juce::Colour (makeRGB (0xEEF2F6)),   // Text
        juce::Colour (makeRGB (0x8D99A6)),   // Muted
        juce::Colour (makeRGB (0x4ADE80)),   // Success
        juce::Colour (makeRGB (0xFFCB6B)),   // Warning
        juce::Colour (makeRGB (0xF07178))    // Danger
    }};
}

RoleTable& table()
{
    static RoleTable t = defaults();
    return t;
}

bool g_light = false;
bool g_loaded = false;

juce::Colour& slot (bool light, int role)
{
    auto& t = table();
    return light ? t.light[juce::jlimit (0, (int) numRoles - 1, role)]
                 : t.dark[juce::jlimit (0, (int) numRoles - 1, role)];
}
} // namespace

const char* roleKey (int role)
{
    static const char* keys[numRoles] { "primary", "secondary", "tertiary", "background",
                                        "surface", "border", "text", "muted", "success",
                                        "warning", "danger" };
    return keys[juce::jlimit (0, (int) numRoles - 1, role)];
}

const char* roleName (int role)
{
    static const char* names[numRoles] { "Primary", "Secondary", "Tertiary", "Background",
                                         "Surface", "Border", "Text", "Muted", "Success",
                                         "Warning", "Danger" };
    return names[juce::jlimit (0, (int) numRoles - 1, role)];
}

juce::uint32 defaultColour (bool light, int role)
{
    auto& t = table();
    auto& r = light ? t.light[role] : t.dark[role];
    return r.getARGB();
}

juce::Colour colour (int role) { return colourFor (g_light, role); }
juce::Colour colourFor (bool light, int role) { return slot (light, role); }

void setRole (bool light, int role, juce::Colour c)
{
    slot (light, role) = c;
    save();
}

void resetRole (bool light, int role)
{
    RoleTable fresh = defaults();
    const int r = juce::jlimit (0, (int) numRoles - 1, role);
    slot (light, r) = light ? fresh.light[r] : fresh.dark[r];
    save();
}

void resetAll (bool light)
{
    RoleTable fresh = defaults();

    for (int i = 0; i < numRoles; ++i)
        slot (light, i) = light ? fresh.light[i] : fresh.dark[i];

    save();
}

juce::File folder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Surface");
}

juce::File themeFile() { return folder().getChildFile ("theme.cfg"); }

void load()
{
    if (g_loaded)
        return;

    g_loaded = true;

    // start from defaults each time so removed/renamed roles fall back cleanly
    table() = defaults();

    juce::File file = themeFile();

    if (! file.existsAsFile())
        return;

    juce::StringArray lines;
    lines.addLines (file.loadFileAsString());

    for (const auto& raw : lines)
    {
        const auto line = raw.trim();

        if (line.isEmpty() || line.startsWith ("#") || line.startsWith (";"))
            continue;

        const auto key = line.upToFirstOccurrenceOf ("=", false, false).trim().toLowerCase();
        const auto value = line.fromFirstOccurrenceOf ("=", false, false).trim();

        bool light = false;
        juce::String roleKeyName;

        if (key.startsWith ("light."))      { light = true;  roleKeyName = key.fromFirstOccurrenceOf (".", false, false); }
        else if (key.startsWith ("dark."))  { light = false; roleKeyName = key.fromFirstOccurrenceOf (".", false, false); }
        else
            continue;

        juce::Colour c;

        if (! parseHex (value, c))
            continue;

        for (int r = 0; r < numRoles; ++r)
            if (roleKeyName == roleKey (r))
                slot (light, r) = c;
    }

    // Migrate the old default blue primary to the new orange defaults, but keep
    // any user-customised colours untouched.
    bool migrated = false;
    RoleTable fresh = defaults();

    if (slot (true, 0).getARGB() == 0xff2563EBu || slot (true, 0).getARGB() == 0xffD19B25u)
    {
        slot (true, 0) = fresh.light[0];
        migrated = true;
    }

    if (slot (false, 0).getARGB() == 0xff7AA2FFu)
    {
        slot (false, 0) = fresh.dark[0];
        migrated = true;
    }

    if (migrated)
        save();
}

void save()
{
    juce::String text;

    for (int mode = 0; mode < 2; ++mode)
    {
        const bool light = mode == 0;
        const char* prefix = light ? "light." : "dark.";

        for (int r = 0; r < numRoles; ++r)
            text << prefix << roleKey (r) << "=" << toHex (colourFor (light, r)) << "\n";
    }

    folder().createDirectory();
    themeFile().replaceWithText (text);
}

bool isLight() { return g_light; }

void setLight (bool light)
{
    load();
    g_light = light;
}

juce::String toHex (juce::Colour c)
{
    return "#" + juce::String::toHexString ((int) c.getRed()).paddedLeft ('0', 2)
               + juce::String::toHexString ((int) c.getGreen()).paddedLeft ('0', 2)
               + juce::String::toHexString ((int) c.getBlue()).paddedLeft ('0', 2);
}

bool parseHex (const juce::String& text, juce::Colour& out)
{
    auto t = text.trim();

    if (t.startsWith ("#"))
        t = t.substring (1);

    if (t.length() != 6)
        return false;

    for (auto ch : t)
        if (! ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')))
            return false;

    out = juce::Colour (0xff000000u | (juce::uint32) t.getHexValue32());
    return true;
}

bool exportTheme (bool light, const juce::File& file, juce::String& error)
{
    juce::String text;
    text << "# Surface theme (" << (light ? "light" : "dark") << ")\n";

    for (int r = 0; r < numRoles; ++r)
        text << roleKey (r) << "=" << toHex (colourFor (light, r)) << "\n";

    if (! file.replaceWithText (text))
    {
        error = "Could not write " + file.getFullPathName();
        return false;
    }

    return true;
}

bool importTheme (bool light, const juce::File& file, juce::String& error)
{
    juce::StringArray lines;
    lines.addLines (file.loadFileAsString());
    int applied = 0;

    for (const auto& raw : lines)
    {
        const auto line = raw.trim();

        if (line.isEmpty() || line.startsWith ("#"))
            continue;

        const auto key = line.upToFirstOccurrenceOf ("=", false, false).trim().toLowerCase();
        auto value = line.fromFirstOccurrenceOf ("=", false, false).trim();

        if (key.startsWith ("light.")) value = value; // accepted below

        juce::Colour c;

        if (! parseHex (value, c))
            continue;

        for (int r = 0; r < numRoles; ++r)
        {
            if (key == roleKey (r) || key == juce::String ("light.") + roleKey (r)
                || key == juce::String ("dark.") + roleKey (r))
            {
                bool targetLight = key.startsWith ("light.") ? true
                                 : key.startsWith ("dark.") ? false : light;
                slot (targetLight, r) = c;
                ++applied;
            }
        }
    }

    if (applied == 0)
    {
        error = "No role=#hex lines found";
        return false;
    }

    save();
    return true;
}

} // namespace Theme

//==============================================================================
namespace
{
char g_crashDevice[160] = "none";
std::atomic<double> g_crashRate { 0.0 };
char g_crashOs[256] = "Windows";
char g_crashApp[64] = "Surface";
bool g_crashInstalled = false;

#if JUCE_WINDOWS
void makeDirs (const char* path)
{
    char buffer[MAX_PATH];
    std::strncpy (buffer, path, MAX_PATH - 1);
    buffer[MAX_PATH - 1] = 0;

    for (char* p = buffer + 1; *p; ++p)
    {
        if (*p == '\\')
        {
            *p = 0;
            CreateDirectoryA (buffer, nullptr);
            *p = '\\';
        }
    }

    CreateDirectoryA (buffer, nullptr);
}

LONG WINAPI crashFilter (EXCEPTION_POINTERS* info)
{
    char local[MAX_PATH] = { 0 };
    if (GetEnvironmentVariableA ("LOCALAPPDATA", local, MAX_PATH) == 0)
        std::strcpy (local, ".");

    char logs[MAX_PATH];
    std::snprintf (logs, sizeof (logs), "%s\\Surface\\logs", local);
    makeDirs (logs);

    SYSTEMTIME st;
    GetLocalTime (&st);

    char file[MAX_PATH];
    std::snprintf (file, sizeof (file), "%s\\crash-%04d%02d%02d-%02d%02d%02d.txt", logs,
                   st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    const unsigned long code = (info != nullptr && info->ExceptionRecord != nullptr)
                                   ? (unsigned long) info->ExceptionRecord->ExceptionCode : 0ul;
    const void* where = (info != nullptr && info->ExceptionRecord != nullptr)
                            ? info->ExceptionRecord->ExceptionAddress : nullptr;

    char text[1024];
    std::snprintf (text, sizeof (text),
                   "Surface crash log\n"
                   "app version: %s\n"
                   "windows version: %s\n"
                   "audio device: %s\n"
                   "sample rate: %.0f Hz\n"
                   "exception: 0x%08lX at %p\n",
                   g_crashApp, g_crashOs, g_crashDevice, g_crashRate.load(), code, where);

    HANDLE h = CreateFileA (file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);

    if (h != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile (h, text, (DWORD) std::strlen (text), &written, nullptr);
        CloseHandle (h);
    }

    return EXCEPTION_EXECUTE_HANDLER;
}
#endif
} // namespace

juce::File logFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getSiblingFile ("Local").getChildFile ("Surface").getChildFile ("logs");
}

void pruneCrashLogs()
{
    const auto dir = logFolder();

    if (! dir.isDirectory())
        return;

    auto files = dir.findChildFiles (juce::File::findFiles, false, "crash-*.txt");
    files.sort();

    const int toRemove = juce::jmax (0, files.size() - 10);

    for (int i = 0; i < toRemove; ++i)
        files[i].deleteFile();
}

void installCrashHandler()
{
    if (g_crashInstalled)
        return;

    g_crashInstalled = true;

    std::snprintf (g_crashApp, sizeof (g_crashApp), "%s", appVersionString().toRawUTF8());
    std::snprintf (g_crashOs, sizeof (g_crashOs), "Windows (type 0x%X)", (unsigned) juce::SystemStats::getOperatingSystemType());

    std::snprintf (g_crashDevice, sizeof (g_crashDevice), "none");

   #if JUCE_WINDOWS
    SetUnhandledExceptionFilter (crashFilter);
   #endif

    pruneCrashLogs();
}

void updateCrashContext (const juce::String& audioDevice, double sampleRate)
{
    std::snprintf (g_crashDevice, sizeof (g_crashDevice), "%s",
                   audioDevice.isNotEmpty() ? audioDevice.toRawUTF8() : "none");
    g_crashRate.store (sampleRate);
}

} // namespace surface
