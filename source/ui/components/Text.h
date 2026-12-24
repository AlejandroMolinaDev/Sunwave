#pragma once

#include <juce_core/juce_core.h>

namespace sunwave::ui
{

/** UI texts are Spanish and written as UTF-8 byte escapes, independent of compiler charset. */
inline juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

} // namespace sunwave::ui
