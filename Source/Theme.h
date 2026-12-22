#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "I18n.h"
#include <array>
#include <vector>

// Themes de couleurs et tailles de boites. Pour ajouter un theme : ajouter une ligne dans allThemes()
// (nom sans accent : il est enregistre tel quel dans les reglages).

namespace pb
{

// Famille d'un module : donne la couleur de son bandeau de titre.
enum class Family { input = 0, output, eq, dynamics, tools, fx, plugin };

struct Theme
{
    const char* name;
    bool dark;
    juce::Colour window, panel, canvas, dots, node, nodeBorder, text, textDim, headerText,
                 port, portRing, cable, cableDrag, accent, selection, meterOk, meterHot, control;
    juce::Colour family[7];
};

inline const std::vector<Theme>& allThemes()
{
    using C = juce::Colour;
    static const std::vector<Theme> themes {
        { "Sombre", true,
          C (0xff14161b), C (0xff191c22), C (0xff101216), C (0xff252932), C (0xff22262d), C (0xff343a46),
          C (0xffe8ebf1), C (0xff8a92a2), C (0xffffffff),
          C (0xff2dd4bf), C (0xff101216), C (0xff2dd4bf), C (0xff7aa2ff), C (0xff2dd4bf), C (0xff8b8cf8),
          C (0xff2dd4a0), C (0xfff0556a), C (0xff2d323c),
          { C (0xff3b82f6), C (0xff14b8c8), C (0xff10b98f), C (0xff8b5cf6), C (0xff6366f1), C (0xffd9468f), C (0xfff59e0b) } },

        { "Clair", false,
          C (0xffebedf0), C (0xfff6f7f9), C (0xfff1f2f5), C (0xffcfd3da), C (0xffffffff), C (0xffc2c7d0),
          C (0xff1d2026), C (0xff5f6672), C (0xffffffff),
          C (0xff1D9E75), C (0xffffffff), C (0xff0F6E56), C (0xff1D9E75), C (0xff185FA5), C (0xff378ADD),
          C (0xff1D9E75), C (0xffE24B4A), C (0xffdfe2e8),
          { C (0xff2B6CB0), C (0xff2A7F9E), C (0xff0F8A6A), C (0xffC2512A), C (0xff6B5FD0), C (0xffB83280), C (0xffC27803) } },

        { "Minuit", true,
          C (0xff0e1420), C (0xff0a101a), C (0xff080d16), C (0xff16213a), C (0xff16202f), C (0xff2a3a52),
          C (0xffe6edf7), C (0xff8796ad), C (0xffffffff),
          C (0xff4fd1c5), C (0xff080d16), C (0xff4fd1c5), C (0xff9cf0e8), C (0xff4f9dff), C (0xff8fc1ff),
          C (0xff4fd1c5), C (0xffff6b6b), C (0xff1d2a40),
          { C (0xff3b7de8), C (0xff2aa6c9), C (0xff1fb39a), C (0xff8f6bf0), C (0xff6a74f0), C (0xffd64fa6), C (0xffe8a33d) } },

        { "Ambre studio", true,
          C (0xff1f1a15), C (0xff1a1612), C (0xff15110d), C (0xff2a231b), C (0xff2b241c), C (0xff4a3d2e),
          C (0xfff3eadf), C (0xffa99a86), C (0xffffffff),
          C (0xffe8a33d), C (0xff15110d), C (0xffe8a33d), C (0xffffd08a), C (0xffe8a33d), C (0xffffd08a),
          C (0xff7fbf5a), C (0xffe24b4a), C (0xff3a3025),
          { C (0xff8a5a1f), C (0xff6f6a2a), C (0xff3f7a4a), C (0xffa8452a), C (0xff7a4a8a), C (0xff9c3f6a), C (0xffc4672a) } },

        { "Matrix", true,
          C (0xff000000), C (0xff020502), C (0xff000000), C (0xff0b3316), C (0xff050d07), C (0xff12602c),
          C (0xffa6ffb8), C (0xff57a86b), C (0xffe4ffea),
          C (0xff00ff41), C (0xff000000), C (0xff00e03a), C (0xffb8ffc8), C (0xff00ff41), C (0xff8dffa6),
          C (0xff00ff41), C (0xffff4d4d), C (0xff0b2212),
          { C (0xff0e6e4a), C (0xff0a7a66), C (0xff129a3c), C (0xff237d18), C (0xff1a6b3a), C (0xff4f8a12), C (0xff7f8a12) } },

        { "Noir pur", true,
          C (0xff000000), C (0xff060606), C (0xff000000), C (0xff262626), C (0xff0e0e0e), C (0xff333333),
          C (0xfff2f2f2), C (0xff8f8f8f), C (0xffffffff),
          C (0xffe6e6e6), C (0xff000000), C (0xffd0d0d0), C (0xffffffff), C (0xffe6e6e6), C (0xffffffff),
          C (0xff7ddb8f), C (0xffff5c5c), C (0xff1c1c1c),
          { C (0xff3a5f94), C (0xff2f7480), C (0xff367a5a), C (0xff66549c), C (0xff505a94), C (0xff94496f), C (0xff96692c) } },

        { "Cyberpunk", true,
          C (0xff0d0717), C (0xff120a20), C (0xff090412), C (0xff2c1a4a), C (0xff1a1030), C (0xff4a2a78),
          C (0xfff3e9ff), C (0xffa48fc4), C (0xffffffff),
          C (0xff00e5ff), C (0xff090412), C (0xffff2fa0), C (0xffffe14a), C (0xff00e5ff), C (0xffffe14a),
          C (0xff2bf5b5), C (0xffff3d5e), C (0xff281844),
          { C (0xff2a6df0), C (0xff0891b2), C (0xff0d9e7e), C (0xff8b3dff), C (0xff5b4df0), C (0xffe01f8a), C (0xffc98a08) } },

        { "Violet nuit", true,
          C (0xff15111f), C (0xff1a1526), C (0xff110d1a), C (0xff2d2540), C (0xff221b33), C (0xff40345e),
          C (0xffeee9f8), C (0xff9c90b5), C (0xffffffff),
          C (0xffb794ff), C (0xff110d1a), C (0xffb794ff), C (0xffe2d2ff), C (0xffa985ff), C (0xffd6c2ff),
          C (0xff5fd6a5), C (0xffff6680), C (0xff2d2444),
          { C (0xff4b74e0), C (0xff2c93b5), C (0xff2a9c7c), C (0xff8a55e8), C (0xff6a5fe0), C (0xffc94c98), C (0xffcf8a35) } },

        { "Rouge studio", true,
          C (0xff151212), C (0xff1b1616), C (0xff100d0d), C (0xff332626), C (0xff241d1d), C (0xff4c3636),
          C (0xfff5eaea), C (0xffa89292), C (0xffffffff),
          C (0xffff5a4f), C (0xff100d0d), C (0xffff5a4f), C (0xffffb0a8), C (0xffff5a4f), C (0xffffa79e),
          C (0xff6fcf7f), C (0xffffd23f), C (0xff332828),
          { C (0xff4a6fa5), C (0xff3a8292), C (0xff4a8a62), C (0xffb8383a), C (0xff7a5aa0), C (0xffb04070), C (0xffc07028) } },

        { "Arctique", true,
          C (0xff2b313c), C (0xff303743), C (0xff262c36), C (0xff434c5e), C (0xff3b4352), C (0xff556074),
          C (0xffeceff4), C (0xffa3afc2), C (0xffffffff),
          C (0xff88c0d0), C (0xff262c36), C (0xff88c0d0), C (0xffd2ebf2), C (0xff88c0d0), C (0xffb8dbe6),
          C (0xffa3be8c), C (0xffe0707b), C (0xff465063),
          { C (0xff5077a8), C (0xff45869a), C (0xff5a8a6c), C (0xff8a6596), C (0xff616fa8), C (0xffa85f88), C (0xffb57850) } },

        { "Sable", false,
          C (0xffefe7da), C (0xfff7f1e7), C (0xfff3ecdf), C (0xffd6c9b2), C (0xfffffcf6), C (0xffcdbfa6),
          C (0xff2c241a), C (0xff6e6250), C (0xffffffff),
          C (0xffb5652b), C (0xfff3ecdf), C (0xff9a5220), C (0xffc97a3f), C (0xffb5652b), C (0xffc97a3f),
          C (0xff5b8a3c), C (0xffcf3f33), C (0xffe6dbc8),
          { C (0xff41719e), C (0xff2e7d86), C (0xff4f7f3f), C (0xffa8542a), C (0xff6f619f), C (0xffa34a72), C (0xffa87416) } }
    };
    return themes;
}

// Vrai pendant --snapshot : on n'ecrit ni ne lit aucun fichier de reglages.
inline bool& testMode() { static bool t = false; return t; }

inline int& currentThemeIndex() { static int i = 0; return i; }
inline const Theme& theme() { return allThemes()[(size_t) currentThemeIndex()]; }
inline juce::Colour familyColour (Family f) { return theme().family[(int) f]; }

//==============================================================================
struct NodeMetrics
{
    const char* name;
    int bodyW, headerH, portsTop, portStep, rowH;
    float font;
};

inline const std::array<NodeMetrics, 3>& allMetrics()
{
    static const std::array<NodeMetrics, 3> m {{
        { "Compact", 190, 22, 28, 16, 20, 11.5f },
        { "Normal",  230, 26, 34, 20, 24, 13.0f },
        { "Grand",   290, 32, 40, 24, 30, 15.0f }
    }};
    return m;
}

inline int& currentSizeIndex() { static int i = 1; return i; }
inline const NodeMetrics& metrics() { return allMetrics()[(size_t) currentSizeIndex()]; }

} // namespace pb
