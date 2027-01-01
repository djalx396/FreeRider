// 396 Core: one compile unit for the whole module (JUCE module convention)
#ifdef CORE396_H_INCLUDED
 #error "Do not include core396.cpp in your own files: link the core396 target instead"
#endif
#include "core396.h"

#include "presets/PresetManager.cpp"
#include "link/ParameterLinks.cpp"
#include "eco/EcoClient.cpp"
#include "processor/CoreProcessor.cpp"
#include "gui/CoreLook.cpp"
#include "gui/PresetBar.cpp"
#include "gui/CoreFooter.cpp"
#include "gui/EcoButton.cpp"
#include "gui/Meters.cpp"
#include "gui/AheadKnob.cpp"
#include "gui/PowerLogo.cpp"
#include "gui/Credits.cpp"
#include "gui/ScalableEditor.cpp"
#include "link/LinkAttachments.cpp"

// last: the Windows half of the Ecosystem Bus (includes windows.h)
#include "eco/EcoBusWindows.cpp"
