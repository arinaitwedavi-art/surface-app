#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace surface
{

// Colour roles (see OPENCODE_BRIEF.md section 3). Each role has a light and a
// dark value; both are editable and persisted in %APPDATA%\Surface\theme.cfg.
namespace Theme
{
enum Role
{
    Primary = 0, Secondary, Tertiary, Background, Surface, Border,
    Text, Muted, Success, Warning, Danger,
    numRoles
};

const char* roleKey (int role);       // "primary"
const char* roleName (int role);      // "Primary"
juce::uint32 defaultColour (bool light, int role);

juce::Colour colour (int role);              // current mode
juce::Colour colourFor (bool light, int role);

void setRole (bool light, int role, juce::Colour c);
void resetRole (bool light, int role);
void resetAll (bool light);

void load();
void save();

bool isLight();
void setLight (bool light);   // called by applyTheme

juce::String toHex (juce::Colour c);                       // "#RRGGBB"
bool parseHex (const juce::String& text, juce::Colour& out);

bool exportTheme (bool light, const juce::File& file, juce::String& error);
bool importTheme (bool light, const juce::File& file, juce::String& error);

juce::File folder();
} // namespace Theme

juce::String appVersionString();

// Crash log: %LOCALAPPDATA%\Surface\logs\crash-YYYYMMDD-HHMMSS.txt, last 10 kept.
void installCrashHandler();
void updateCrashContext (const juce::String& audioDevice, double sampleRate);
juce::File logFolder();
void pruneCrashLogs();

} // namespace surface
