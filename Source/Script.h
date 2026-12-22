#pragma once

#include "Modules.h"
#include <map>
#include <set>
#include <string>
#include <vector>

// Petit langage pour creer un effet par du code (modules ".pbmodule").
//
//     param drive = 12, 0, 36, "dB", "Drive"          reglage : depart, minimum, maximum, unite, nom affiche (et "log" pour les frequences)
//     choice mode = 0, "Mode", "Doux", "Dur"          liste de choix : numero de depart, nom, choix
//     toggle on = 1, "Actif"                          interrupteur
//     channel { x = tanh (x * gain (drive)) }         le meme code pour la gauche et pour la droite
//     left = ...   right = ...                        ou chaque cote a la main
//
// Le code est execute pour chaque echantillon. Les variables gardent leur valeur d'un echantillon a l'autre.
//
// Securite : le code est traduit en instructions de calcul, et rien d'autre n'existe dans ce langage (ni fichier, ni reseau, ni
// programme). Il n'y a pas de boucle libre : "repeat" est deplie a la traduction. Le nombre d'instructions et la memoire sont limites,
// donc un code recu ne peut ni bloquer le son, ni remplir l'ordinateur.

namespace pb
{
namespace script
{
inline constexpr int maxCodeLength = 24000, maxTokens = 12000, maxInstructions = 6000, maxRegisters = 12000, maxParams = 24, maxRepeat = 64, maxInline = 12;
inline constexpr double maxDelaySeconds = 60.0, delayDefault = 2.0;

enum Op : juce::uint8
{
    opSet, opAdd, opSub, opMul, opDiv, opMod, opPow, opNeg, opNot,
    opEq, opNe, opLt, opGt, opLe, opGe, opAnd, opOr,
    opJump, opJumpIfZero,
    opSin, opCos, opTan, opAsin, opAcos, opAtan, opTanh, opExp, opLog, opLog2, opLog10, opSqrt, opAbs, opFloor, opCeil, opRound, opFrac, opSign,
    opMin, opMax, opClamp, opMix, opStep, opFold, opSoftClip, opQuantize, opGain, opToDb,
    opNoise, opSine, opSaw, opSquare, opTriangle,
    opSmooth, opFollow, opHold, opOnePole, opDcBlock,
    opLowpass, opHighpass, opBandpass, opNotch, opPeak, opLowShelf, opHighShelf,
    opDelay, opComb, opAllpass, opPitch,
    opRead, opWrite
};

struct Instr
{
    Op op = opSet;
    int d = 0, a = 0, b = 0, c = 0, e = 0;       // destination et sources (numeros de registres)
    int s = -1;                                  // etat interne (filtre, oscillateur...) ou destination d'un saut
    int m = -1;                                  // memoire (retard, tableau)
};

struct Param
{
    juce::String id, label, unit;
    double def = 0.0, lo = 0.0, hi = 1.0;
    bool logarithmic = false, toggle = false;
    juce::StringArray choices;
    int reg = 0;
};

struct Memory { double seconds = 0.0; int samples = 0; };       // l'un ou l'autre

struct Program
{
    bool ok = false;
    juce::String error;
    int errorLine = 0;

    std::vector<Param> params;
    std::vector<Instr> start, code;
    std::vector<std::pair<int, double>> initial;                // registres qui ne partent pas de zero
    std::vector<Memory> memories;
    int numRegisters = 0, numStates = 0, weight = 0;
    int left = 0, right = 0, sr = 0, time = 0;

    double memorySeconds() const
    {
        double t = 0.0;
        for (auto& m : memories)
            t += m.seconds + m.samples / 48000.0;
        return t;
    }
};

//==============================================================================
struct Function { const char* name; Op op; int minArgs, maxArgs, weight; bool state, memory; const char* usage; const char* help; };

// Toutes les fonctions du langage ; sert aussi a l'aide affichee a cote du code.
inline const std::vector<Function>& functions()
{
    static const std::vector<Function> f {
        { "lowpass",   opLowpass,   2, 3, 10, true, false, "lowpass (x, freq, q)", "Filtre passe-bas : garde les graves" },
        { "highpass",  opHighpass,  2, 3, 10, true, false, "highpass (x, freq, q)", "Filtre passe-haut : garde les aigus" },
        { "bandpass",  opBandpass,  2, 3, 10, true, false, "bandpass (x, freq, q)", "Garde seulement une zone" },
        { "notch",     opNotch,     2, 3, 10, true, false, "notch (x, freq, q)", "Enlève seulement une zone" },
        { "peak",      opPeak,      4, 4, 10, true, false, "peak (x, freq, q, dB)", "Monte ou baisse une zone" },
        { "lowshelf",  opLowShelf,  3, 3, 10, true, false, "lowshelf (x, freq, dB)", "Monte ou baisse tous les graves" },
        { "highshelf", opHighShelf, 3, 3, 10, true, false, "highshelf (x, freq, dB)", "Monte ou baisse tous les aigus" },
        { "onepole",   opOnePole,   2, 2, 4,  true, false, "onepole (x, freq)", "Passe-bas très doux" },
        { "dcblock",   opDcBlock,   1, 1, 3,  true, false, "dcblock (x)", "Recentre le son après une distorsion" },
        { "delay",     opDelay,     2, 3, 6,  false, true, "delay (x, ms, max)", "Le son d'il y a « ms » millisecondes (2000 au plus)" },
        { "comb",      opComb,      3, 4, 7,  false, true, "comb (x, ms, retour)", "Écho très court qui se répète (résonance)" },
        { "allpass",   opAllpass,   3, 4, 7,  false, true, "allpass (x, ms, retour)", "Étale le son : base d'une réverbération" },
        { "pitch",     opPitch,     2, 2, 14, true, true,  "pitch (x, demitons)", "Change la hauteur sans changer la vitesse" },
        { "sine",      opSine,      1, 2, 6,  true, false, "sine (freq, phase)", "Onde ronde de -1 à 1 (phase de 0 à 1)" },
        { "triangle",  opTriangle,  1, 2, 4,  true, false, "triangle (freq, phase)", "Onde triangle de -1 à 1" },
        { "saw",       opSaw,       1, 2, 4,  true, false, "saw (freq, phase)", "Dent de scie de -1 à 1" },
        { "square",    opSquare,    1, 2, 4,  true, false, "square (freq, phase)", "Onde carrée : -1 ou 1" },
        { "noise",     opNoise,     0, 0, 3,  true, false, "noise ()", "Bruit blanc de -1 à 1" },
        { "follow",    opFollow,    3, 3, 5,  true, false, "follow (x, attaque, relâche)", "Volume du son, avec ses temps en ms" },
        { "smooth",    opSmooth,    2, 2, 4,  true, false, "smooth (x, ms)", "Adoucit une valeur qui saute" },
        { "hold",      opHold,      2, 2, 4,  true, false, "hold (x, freq)", "Garde la même valeur entre deux mesures" },
        { "gain",      opGain,      1, 1, 5,  false, false, "gain (dB)", "Transforme des dB en multiplicateur" },
        { "todb",      opToDb,      1, 1, 5,  false, false, "todb (x)", "Transforme un niveau en dB" },
        { "tanh",      opTanh,      1, 1, 5,  false, false, "tanh (x)", "Saturation douce" },
        { "softclip",  opSoftClip,  1, 1, 2,  false, false, "softclip (x)", "Écrête en arrondissant" },
        { "fold",      opFold,      1, 1, 3,  false, false, "fold (x)", "Replie le son quand il dépasse 1" },
        { "quantize",  opQuantize,  2, 2, 2,  false, false, "quantize (x, niveaux)", "Arrondit en marches d'escalier" },
        { "clamp",     opClamp,     3, 3, 1,  false, false, "clamp (x, min, max)", "Empêche de sortir des limites" },
        { "mix",       opMix,       3, 3, 1,  false, false, "mix (a, b, dosage)", "Mélange : 0 = a, 1 = b" },
        { "min",       opMin,       2, 2, 1,  false, false, "min (a, b)", "Le plus petit des deux" },
        { "max",       opMax,       2, 2, 1,  false, false, "max (a, b)", "Le plus grand des deux" },
        { "abs",       opAbs,       1, 1, 1,  false, false, "abs (x)", "Valeur sans le signe" },
        { "sign",      opSign,      1, 1, 1,  false, false, "sign (x)", "-1, 0 ou 1" },
        { "step",      opStep,      2, 2, 1,  false, false, "step (seuil, x)", "1 si x atteint le seuil, sinon 0" },
        { "frac",      opFrac,      1, 1, 1,  false, false, "frac (x)", "Partie après la virgule" },
        { "floor",     opFloor,     1, 1, 1,  false, false, "floor (x)", "Arrondit en dessous" },
        { "ceil",      opCeil,      1, 1, 1,  false, false, "ceil (x)", "Arrondit au-dessus" },
        { "round",     opRound,     1, 1, 1,  false, false, "round (x)", "Arrondit au plus proche" },
        { "mod",       opMod,       2, 2, 4,  false, false, "mod (a, b)", "Reste de la division" },
        { "pow",       opPow,       2, 2, 8,  false, false, "pow (a, b)", "a puissance b" },
        { "sqrt",      opSqrt,      1, 1, 3,  false, false, "sqrt (x)", "Racine carrée" },
        { "exp",       opExp,       1, 1, 5,  false, false, "exp (x)", "Exponentielle" },
        { "log",       opLog,       1, 1, 5,  false, false, "log (x)", "Logarithme" },
        { "log2",      opLog2,      1, 1, 5,  false, false, "log2 (x)", "Logarithme en base 2" },
        { "log10",     opLog10,     1, 1, 5,  false, false, "log10 (x)", "Logarithme en base 10" },
        { "sin",       opSin,       1, 1, 5,  false, false, "sin (x)", "Sinus (en radians)" },
        { "cos",       opCos,       1, 1, 5,  false, false, "cos (x)", "Cosinus (en radians)" },
        { "tan",       opTan,       1, 1, 6,  false, false, "tan (x)", "Tangente (en radians)" },
        { "asin",      opAsin,      1, 1, 6,  false, false, "asin (x)", "Arc sinus" },
        { "acos",      opAcos,      1, 1, 6,  false, false, "acos (x)", "Arc cosinus" },
        { "atan",      opAtan,      1, 1, 6,  false, false, "atan (x)", "Arc tangente" }
    };
    return f;
}

inline double finite (double v) { return std::isfinite (v) ? v : 0.0; }

// Calculs sans etat : utilises par le moteur et, a la traduction, pour les expressions constantes.
inline double pure (Op op, double a, double b, double c)
{
    switch (op)
    {
        case opSet:  return a;
        case opAdd:  return a + b;
        case opSub:  return a - b;
        case opMul:  return a * b;
        case opDiv:  return b == 0.0 ? 0.0 : a / b;
        case opMod:  return b == 0.0 ? 0.0 : a - b * std::floor (a / b);
        case opPow:  return finite (std::pow (a, b));
        case opNeg:  return -a;
        case opNot:  return a == 0.0 ? 1.0 : 0.0;
        case opEq:   return a == b ? 1.0 : 0.0;
        case opNe:   return a != b ? 1.0 : 0.0;
        case opLt:   return a < b ? 1.0 : 0.0;
        case opGt:   return a > b ? 1.0 : 0.0;
        case opLe:   return a <= b ? 1.0 : 0.0;
        case opGe:   return a >= b ? 1.0 : 0.0;
        case opAnd:  return a != 0.0 && b != 0.0 ? 1.0 : 0.0;
        case opOr:   return a != 0.0 || b != 0.0 ? 1.0 : 0.0;
        case opSin:  return std::sin (a);
        case opCos:  return std::cos (a);
        case opTan:  return std::tan (a);
        case opAsin: return std::asin (juce::jlimit (-1.0, 1.0, a));
        case opAcos: return std::acos (juce::jlimit (-1.0, 1.0, a));
        case opAtan: return std::atan (a);
        case opTanh: return std::tanh (a);
        case opExp:  return std::exp (juce::jmin (a, 700.0));
        case opLog:  return std::log (juce::jmax (a, 1.0e-300));
        case opLog2: return std::log2 (juce::jmax (a, 1.0e-300));
        case opLog10: return std::log10 (juce::jmax (a, 1.0e-300));
        case opSqrt: return std::sqrt (juce::jmax (0.0, a));
        case opAbs:  return std::abs (a);
        case opFloor: return std::floor (a);
        case opCeil: return std::ceil (a);
        case opRound: return std::floor (a + 0.5);
        case opFrac: return a - std::floor (a);
        case opSign: return a > 0.0 ? 1.0 : (a < 0.0 ? -1.0 : 0.0);
        case opMin:  return a < b ? a : b;
        case opMax:  return a > b ? a : b;
        case opClamp: return a < b ? b : (a > c ? c : a);
        case opMix:  return a + (b - a) * c;
        case opStep: return b >= a ? 1.0 : 0.0;
        case opFold: { const double t = a * 0.25 + 0.25; return 1.0 - 4.0 * std::abs (t - std::floor (t) - 0.5); }
        case opSoftClip: { const double x = juce::jlimit (-1.5, 1.5, a); return x - x * x * x * (4.0 / 27.0); }
        case opQuantize: { const double n = juce::jmax (1.0, b); return std::floor (a * n + 0.5) / n; }
        case opGain: return std::pow (10.0, juce::jlimit (-300.0, 120.0, a) * 0.05);
        case opToDb: return 20.0 * std::log10 (juce::jmax (std::abs (a), 1.0e-9));
        default:     return 0.0;
    }
}

//==============================================================================
// Traduit le texte en instructions, en une passe. Les fonctions, "channel" et "repeat" sont recopies a chaque utilisation :
// chaque copie a ainsi ses propres filtres et ses propres variables.
class Compiler
{
public:
    static Program compile (const juce::String& source)
    {
        Compiler c;
        c.run (source);
        return std::move (c.p);
    }

private:
    enum class T { number, name, text, symbol, newline, end };
    struct Token { T type; juce::String s; double n = 0.0; int line = 1; };
    struct Failure {};
    using Scope = std::map<juce::String, int>;
    struct UserFunction { juce::StringArray args; int body = 0; };

    [[noreturn]] void fail (const juce::String& message)
    {
        p.error = message;
        p.errorLine = pos < (int) tokens.size() ? tokens[(size_t) pos].line : 0;
        throw Failure();
    }
    [[noreturn]] void failAt (int token, const juce::String& message) { pos = token; fail (message); }

    void run (const juce::String& source)
    {
        try
        {
            if (source.length() > maxCodeLength)
                fail (fr ("Le code est trop long."));
            tokenise (source);
            target = &p.code;
            p.left = global ("left");
            p.right = global ("right");
            p.sr = global ("sr");
            p.time = global ("time");
            globals["pi"] = constant (juce::MathConstants<double>::pi);
            locked = { "sr", "time", "pi" };

            while (! at (T::end))
            {
                if (at (T::newline)) { ++pos; continue; }
                item();
            }
            p.numRegisters = nextReg;
            p.ok = true;
        }
        catch (const Failure&)
        {
            p.ok = false;
        }
    }

    //--- decoupage du texte
    void tokenise (const juce::String& source)
    {
        auto c = source.getCharPointer();
        int line = 1, depth = 0;
        auto push = [&] (Token t)
        {
            t.line = line;
            tokens.push_back (std::move (t));
            if ((int) tokens.size() > maxTokens)
                failAt ((int) tokens.size() - 1, fr ("Le code est trop long."));
        };
        auto isAlpha = [] (juce::juce_wchar w) { return (w >= 'a' && w <= 'z') || (w >= 'A' && w <= 'Z') || w == '_'; };
        auto isDigit = [] (juce::juce_wchar w) { return w >= '0' && w <= '9'; };

        while (! c.isEmpty())
        {
            const auto w = *c;
            if (w == '\n' || w == ';')
            {
                if (depth == 0 || w == ';')
                    push ({ T::newline, {} });
                if (w == '\n')
                    ++line;
                ++c;
            }
            else if (w == ' ' || w == '\t' || w == '\r' || w == 0xa0)
            {
                ++c;
            }
            else if (w == '#' || (w == '/' && c[1] == '/'))
            {
                while (! c.isEmpty() && *c != '\n')
                    ++c;
            }
            else if (isDigit (w) || (w == '.' && isDigit (c[1])))
            {
                juce::String s;
                while (isDigit (*c) || *c == '.')
                    s << juce::String::charToString (c.getAndAdvance());
                if ((*c == 'e' || *c == 'E') && (isDigit (c[1]) || ((c[1] == '-' || c[1] == '+') && isDigit (c[2]))))
                {
                    s << "e";
                    ++c;
                    if (*c == '-' || *c == '+')
                        s << juce::String::charToString (c.getAndAdvance());
                    while (isDigit (*c))
                        s << juce::String::charToString (c.getAndAdvance());
                }
                push ({ T::number, s, finite (s.getDoubleValue()) });
            }
            else if (isAlpha (w))
            {
                juce::String s;
                while (isAlpha (*c) || isDigit (*c))
                    s << juce::String::charToString (c.getAndAdvance());
                push ({ T::name, s });
            }
            else if (w == '"')
            {
                juce::String s;
                ++c;
                while (! c.isEmpty() && *c != '"' && *c != '\n')
                    s << juce::String::charToString (c.getAndAdvance());
                push ({ T::text, s });
                if (*c != '"')
                    failAt ((int) tokens.size() - 1, fr ("Il manque un guillemet à la fin du texte."));
                ++c;
            }
            else
            {
                static const char* const two[] = { "==", "!=", "<=", ">=", "&&", "||", "+=", "-=", "*=", "/=" };
                juce::String s = juce::String::charToString (w);
                for (auto* t : two)
                    if (w == (juce::juce_wchar) t[0] && c[1] == (juce::juce_wchar) t[1])
                        s = t;
                const bool known = s.length() == 2 || juce::String ("+-*/%^()[]{}=<>!?:,").containsChar (w);
                push ({ T::symbol, s });
                if (! known)
                    failAt ((int) tokens.size() - 1, fr ("Signe inattendu : ") + s);
                if (s == "(" || s == "[") ++depth;
                if (s == ")" || s == "]") depth = juce::jmax (0, depth - 1);
                c += s.length();
            }
        }
        push ({ T::newline, {} });
        push ({ T::end, {} });

        for (size_t i = 0; i + 1 < tokens.size(); ++i)          // noms qui recoivent une valeur quelque part
            if (tokens[i].type == T::name && tokens[i + 1].type == T::symbol
                && juce::StringArray { "=", "+=", "-=", "*=", "/=" }.contains (tokens[i + 1].s))
                assigned.insert (tokens[i].s);
    }

    //--- aides de lecture
    const Token& now() const { return tokens[(size_t) pos]; }
    bool at (T t) const { return now().type == t; }
    bool at (const char* s) const { return (now().type == T::symbol || now().type == T::name) && now().s == s; }
    bool accept (const char* s) { if (! at (s)) return false; ++pos; return true; }
    void expect (const char* s) { if (! accept (s)) fail (fr ("Il manque : ") + juce::String (s)); }
    void skipLines() { while (at (T::newline)) ++pos; }
    void endOfStatement() { if (! at (T::newline) && ! at ("}") && ! at (T::end)) fail (fr ("Ligne incomprise à partir de : ") + now().s); }

    juce::String name()
    {
        if (! at (T::name))
            fail (fr ("Il manque un nom ici."));
        return tokens[(size_t) pos++].s;
    }
    juce::String text()
    {
        if (! at (T::text))
            fail (fr ("Il manque un texte entre guillemets."));
        return tokens[(size_t) pos++].s;
    }
    double constantValue()
    {
        const int start = pos;
        const auto v = constants.find (expression());
        if (v == constants.end())
            failAt (start, fr ("Il faut un nombre fixe ici."));
        return v->second;
    }

    void checkNewName (const juce::String& n)
    {
        static const juce::StringArray words { "param", "choice", "toggle", "var", "buffer", "start", "function", "channel", "repeat", "as", "if", "else", "return", "log", "x", "left", "right", "sr", "time", "pi" };
        bool used = words.contains (n) || globals.count (n) > 0 || buffers.count (n) > 0 || userFunctions.count (n) > 0;
        for (auto& f : functions())
            used = used || n == f.name;
        if (used)
            failAt (pos - 1, fr ("Ce nom est déjà utilisé : ") + n);
        if (n.length() > 24)
            failAt (pos - 1, fr ("Ce nom est trop long : ") + n);
    }

    //--- registres
    int newRegister()
    {
        if (nextReg >= maxRegisters)
            fail (fr ("Ce code demande trop de calculs."));
        return nextReg++;
    }
    int global (const juce::String& n) { return globals[n] = newRegister(); }
    int constant (double v)
    {
        v = finite (v);
        if (const auto it = byValue.find (v); it != byValue.end())
            return it->second;
        const int r = newRegister();
        byValue[v] = r;
        constants[r] = v;
        p.initial.push_back ({ r, v });
        return r;
    }

    int emit (Op op, int weight, int a = 0, int b = 0, int c = 0, int e = 0, int dest = -1)
    {
        Instr i;
        i.op = op;
        i.a = a; i.b = b; i.c = c; i.e = e;
        i.d = dest >= 0 ? dest : newRegister();
        target->push_back (i);
        p.weight += weight;
        if ((int) (p.code.size() + p.start.size()) > maxInstructions)
            fail (fr ("Ce code demande trop de calculs."));
        return i.d;
    }

    int math (Op op, int weight, int a, int b = -1, int c = -1)
    {
        const auto isConst = [this] (int r) { return r < 0 || constants.count (r) > 0; };
        const auto value = [this] (int r) { return r < 0 ? 0.0 : constants[r]; };
        if (isConst (a) && isConst (b) && isConst (c))
            return constant (pure (op, value (a), value (b), value (c)));
        return emit (op, weight, a, juce::jmax (0, b), juce::jmax (0, c));
    }

    int find (const juce::String& n)
    {
        if (local != nullptr)
            if (const auto it = local->find (n); it != local->end())
                return it->second;
        if (const auto it = globals.find (n); it != globals.end())
            return it->second;
        return -1;
    }

    int variable (const juce::String& n)              // lecture : la variable peut etre remplie plus bas (elle vaut alors 0 au debut)
    {
        if (const int r = find (n); r >= 0)
            return r;
        if (n == "x")
            failAt (pos - 1, fr ("« x » n'existe que dans « channel { } ». Ailleurs, utilise « left » et « right »."));
        if (assigned.count (n) == 0)
            failAt (pos - 1, fr ("Nom inconnu : ") + n);
        return create (n);
    }

    int create (const juce::String& n)
    {
        checkNewName (n);
        const int r = newRegister();
        if (local != nullptr) (*local)[n] = r; else globals[n] = r;
        return r;
    }

    //--- elements du programme
    void item()
    {
        if (at (T::name) && tokens[(size_t) pos + 1].type == T::name)
        {
            const auto w = now().s;
            if (w == "param")    { ++pos; declareParam(); return; }
            if (w == "choice")   { ++pos; declareChoice(); return; }
            if (w == "toggle")   { ++pos; declareToggle(); return; }
            if (w == "function") { ++pos; declareFunction(); return; }
            if (w == "var")
            {
                ++pos;
                const auto n = name();
                checkNewName (n);
                expect ("=");
                const double v = constantValue();
                p.initial.push_back ({ global (n), v });
                endOfStatement();
                return;
            }
            if (w == "buffer")
            {
                ++pos;
                const auto n = name();
                checkNewName (n);
                expect ("=");
                const double v = constantValue();
                if (v < 1.0 || v > maxDelaySeconds * 48000.0)
                    fail (fr ("Ce code demande trop de mémoire."));
                buffers[n] = memory ({ 0.0, (int) v });
                endOfStatement();
                return;
            }
        }
        if (at ("start") && tokens[(size_t) pos + 1].s == "{")
        {
            ++pos;
            target = &p.start;
            block();
            target = &p.code;
            return;
        }
        statement();
    }

    int memory (Memory m)
    {
        p.memories.push_back (m);
        if (p.memorySeconds() > maxDelaySeconds || p.memories.size() > 128)
            fail (fr ("Ce code demande trop de mémoire."));
        return (int) p.memories.size() - 1;
    }

    Param& addParam()
    {
        const auto n = name();
        checkNewName (n);
        if ((int) p.params.size() >= maxParams)
            fail (fr ("Trop de réglages : 24 au plus."));
        expect ("=");
        Param q;
        q.id = n;
        q.label = n;
        q.reg = global (n);
        locked.insert (n);
        p.params.push_back (q);
        return p.params.back();
    }

    static juce::String label (const juce::String& s, int maxLen)
    {
        juce::String out;
        for (auto c = s.getCharPointer(); ! c.isEmpty();)
        {
            const auto w = c.getAndAdvance();
            if (w >= 32 && w != 127 && ! (w >= 0x80 && w < 0xa0) && ! (w >= 0x200b && w <= 0x202e) && ! (w >= 0x2060 && w <= 0x206f) && w != 0xfeff)
                out << juce::String::charToString (w);
        }
        return out.trim().substring (0, maxLen);
    }

    void declareParam()
    {
        auto& q = addParam();
        const int start = pos;
        q.def = constantValue();
        expect (",");
        q.lo = constantValue();
        expect (",");
        q.hi = constantValue();
        if (accept (","))
        {
            q.unit = label (text(), 8);
            if (accept (","))
            {
                q.label = label (text(), 24);
                if (accept (","))
                {
                    expect ("log");
                    q.logarithmic = true;
                }
            }
        }
        if (q.hi - q.lo < 1.0e-6 || std::abs (q.lo) > 1.0e6 || std::abs (q.hi) > 1.0e6)
            failAt (start, fr ("Le maximum doit être plus grand que le minimum."));
        if (q.logarithmic && q.lo <= 0.0)
            failAt (start, fr ("Avec « log », le minimum doit être plus grand que 0."));
        if (q.label.isEmpty())
            q.label = q.id;
        q.def = juce::jlimit (q.lo, q.hi, q.def);
        endOfStatement();
    }

    void declareChoice()
    {
        auto& q = addParam();
        q.def = constantValue();
        expect (",");
        q.label = label (text(), 24);
        while (accept (","))
            q.choices.add (label (text(), 24));
        if (q.choices.size() < 2 || q.choices.size() > 16)
            fail (fr ("Une liste doit avoir de 2 à 16 choix."));
        if (q.label.isEmpty())
            q.label = q.id;
        q.hi = q.choices.size() - 1;
        q.def = juce::jlimit (0.0, q.hi, std::floor (q.def + 0.5));
        endOfStatement();
    }

    void declareToggle()
    {
        auto& q = addParam();
        q.def = constantValue() != 0.0 ? 1.0 : 0.0;
        if (accept (","))
            q.label = label (text(), 24);
        if (q.label.isEmpty())
            q.label = q.id;
        q.toggle = true;
        endOfStatement();
    }

    void declareFunction()
    {
        const auto n = name();
        checkNewName (n);
        UserFunction f;
        expect ("(");
        while (! at (")"))
        {
            f.args.add (name());
            if (! accept (","))
                break;
        }
        expect (")");
        skipLines();
        if (! at ("{"))
            expect ("{");
        f.body = pos;
        int depth = 0;                                          // le contenu est traduit a chaque appel
        do
        {
            if (at (T::end)) fail (fr ("Il manque : ") + "}");
            if (at ("{")) ++depth;
            if (at ("}")) --depth;
            ++pos;
        }
        while (depth > 0);
        userFunctions[n] = f;
    }

    //--- instructions
    void block()
    {
        count();
        skipLines();
        expect ("{");
        for (;;)
        {
            skipLines();
            if (at (T::end)) fail (fr ("Il manque : ") + "}");
            if (accept ("}")) return;
            count();
            statement();
        }
    }

    // Des "repeat" vides l'un dans l'autre ne produisent aucune instruction, mais dureraient des heures : le travail est compte aussi.
    void count()
    {
        if (++work > 400000)
            fail (fr ("Ce code demande trop de calculs."));
    }

    struct Depth
    {
        explicit Depth (Compiler& c) : owner (c)
        {
            if (owner.depth >= 60)
                owner.fail (fr ("Ce code est trop imbriqué."));
            owner.count();
            ++owner.depth;
        }
        ~Depth() { --owner.depth; }
        Compiler& owner;
    };

    void statement()
    {
        const Depth guard (*this);
        if (at ("if"))
        {
            ++pos;
            expect ("(");
            const int cond = expression();
            expect (")");
            const int skip = jump (opJumpIfZero, cond);
            block();
            const int save = pos;
            skipLines();
            if (accept ("else"))
            {
                const int over = jump (opJump, 0);
                land (skip);
                skipLines();
                if (at ("if")) statement(); else block();
                land (over);
            }
            else
            {
                pos = save;
                land (skip);
            }
            return;
        }

        if (at ("repeat"))
        {
            ++pos;
            const int start = pos;
            const double count = constantValue();
            if (count < 1.0 || count > maxRepeat || count != std::floor (count))
                failAt (start, fr ("« repeat » accepte un nombre fixe de 1 à 64."));
            juce::String counter;
            if (accept ("as"))
            {
                counter = name();
                if (find (counter) >= 0)
                    failAt (pos - 1, fr ("Ce nom est déjà utilisé : ") + counter);
            }
            skipLines();
            const int body = pos;
            for (int i = 0; i < (int) count; ++i)
            {
                pos = body;
                auto& scope = local != nullptr ? *local : globals;
                if (counter.isNotEmpty())
                    scope[counter] = constant (i);
                block();
                if (counter.isNotEmpty())
                    scope.erase (counter);
            }
            return;
        }

        if (at ("channel"))
        {
            if (local != nullptr)
                fail (fr ("« channel » ne peut pas être ici."));
            ++pos;
            skipLines();
            const int body = pos;
            for (int side = 0; side < 2; ++side)
            {
                pos = body;
                Scope mine;
                mine["x"] = side == 0 ? p.left : p.right;
                mine["side"] = constant (side);
                local = &mine;
                block();
                local = nullptr;
            }
            return;
        }

        if (at ("return"))
        {
            if (returned == nullptr)
                fail (fr ("« return » ne s'utilise que dans une fonction."));
            ++pos;
            const int v = expression();
            if (*returned < 0)
                *returned = newRegister();
            emit (opSet, 1, v, 0, 0, 0, *returned);
            endOfStatement();
            return;
        }

        // nom = ..., nom += ..., tableau[i] = ...
        if (at (T::name))
        {
            const auto n = now().s;
            const auto& next = tokens[(size_t) pos + 1];
            if (next.type == T::symbol && next.s == "[" && buffers.count (n) > 0)
            {
                const int save = pos;
                pos += 2;
                const int index = expression();
                expect ("]");
                if (accept ("="))
                {
                    const int v = expression();
                    emit (opWrite, 3, index, v);
                    target->back().m = buffers[n];
                    endOfStatement();
                    return;
                }
                pos = save;
            }
            static const juce::StringArray assigns { "=", "+=", "-=", "*=", "/=" };
            const int kind = next.type == T::symbol ? assigns.indexOf (next.s) : -1;
            if (kind >= 0)
            {
                const bool isLocal = local != nullptr && local->count (n) > 0;
                if (! isLocal && locked.count (n) > 0)
                    fail (fr ("Cette valeur ne peut pas être changée : ") + n);
                if (isLocal && constants.count ((*local)[n]) > 0)
                    fail (fr ("Cette valeur ne peut pas être changée : ") + n);
                ++pos;
                int dest = find (n);
                if (dest < 0)
                    dest = create (n);
                ++pos;
                const int v = expression();
                static const Op ops[] = { opSet, opAdd, opSub, opMul, opDiv };
                if (kind == 0) emit (opSet, 1, v, 0, 0, 0, dest);
                else           emit (ops[kind], 1, dest, v, 0, 0, dest);
                endOfStatement();
                return;
            }
        }
        expression();
        endOfStatement();
    }

    int jump (Op op, int cond)
    {
        Instr i;
        i.op = op;
        i.a = cond;
        target->push_back (i);
        p.weight += 1;
        return (int) target->size() - 1;
    }
    void land (int instruction) { (*target)[(size_t) instruction].s = (int) target->size(); }

    //--- expressions, de la priorite la plus faible a la plus forte
    int expression()
    {
        const Depth guard (*this);
        const int cond = binary (0);
        if (! accept ("?"))
            return cond;
        skipLines();
        const int result = newRegister();
        const int skip = jump (opJumpIfZero, cond);
        const int yes = expression();
        emit (opSet, 1, yes, 0, 0, 0, result);
        const int over = jump (opJump, 0);
        skipLines();
        expect (":");
        skipLines();
        land (skip);
        const int no = expression();
        emit (opSet, 1, no, 0, 0, 0, result);
        land (over);
        return result;
    }

    int binary (int level)
    {
        struct Level { const char* s; Op op; int level; int weight; };
        static const Level ops[] = { { "||", opOr, 0, 1 }, { "&&", opAnd, 1, 1 }, { "==", opEq, 2, 1 }, { "!=", opNe, 2, 1 }, { "<=", opLe, 3, 1 }, { ">=", opGe, 3, 1 },
                                     { "<", opLt, 3, 1 }, { ">", opGt, 3, 1 }, { "+", opAdd, 4, 1 }, { "-", opSub, 4, 1 }, { "*", opMul, 5, 1 }, { "/", opDiv, 5, 2 }, { "%", opMod, 5, 4 } };
        if (level > 5)
            return unary();
        int a = binary (level + 1);
        for (;;)
        {
            const Level* found = nullptr;
            for (auto& o : ops)
                if (o.level == level && now().type == T::symbol && now().s == o.s)
                    found = &o;
            if (found == nullptr)
                return a;
            ++pos;
            skipLines();
            const int b = binary (level + 1);
            a = math (found->op, found->weight, a, b);
        }
    }

    int unary()
    {
        const Depth guard (*this);
        if (accept ("-")) return math (opNeg, 1, unary());
        if (accept ("+")) return unary();
        if (accept ("!")) return math (opNot, 1, unary());
        const int a = primary();
        if (accept ("^"))
            return math (opPow, 8, a, unary());
        return a;
    }

    int primary()
    {
        if (at (T::number))
            return constant (tokens[(size_t) pos++].n);
        if (accept ("("))
        {
            const int v = expression();
            expect (")");
            return v;
        }
        if (! at (T::name))
            fail (at (T::newline) || at (T::end) ? fr ("La ligne n'est pas finie.") : fr ("Signe inattendu : ") + now().s);

        const auto n = name();
        if (at ("("))
            return call (n);
        if (at ("[") )
        {
            const auto b = buffers.find (n);
            if (b == buffers.end())
                failAt (pos - 1, fr ("Nom inconnu : ") + n);
            ++pos;
            const int index = expression();
            expect ("]");
            const int r = emit (opRead, 3, index);
            target->back().m = b->second;
            return r;
        }
        return variable (n);
    }

    int call (const juce::String& n)
    {
        const int where = pos - 1;
        std::vector<int> args;
        expect ("(");
        while (! at (")"))
        {
            args.push_back (expression());
            if (! accept (","))
                break;
        }
        expect (")");

        if (const auto u = userFunctions.find (n); u != userFunctions.end())
            return inlineCall (u->second, args, where);

        for (auto& f : functions())
        {
            if (n != f.name)
                continue;
            if ((int) args.size() < f.minArgs || (int) args.size() > f.maxArgs)
                failAt (where, fr ("Cette fonction s'écrit : ") + fr (f.usage));
            args.resize (4, -1);
            if (! f.state && ! f.memory)
                return math (f.op, f.weight, args[0], args[1], args[2]);

            Memory m;
            if (f.memory)
            {
                // reserve juste ce qu'il faut : la duree si elle est fixe, sinon le maximum indique, sinon deux secondes
                const int limitArg = f.op == opDelay ? 2 : (f.op == opPitch ? -1 : 3);
                double seconds = delayDefault;
                if (f.op == opPitch) seconds = 0.2;
                else if (limitArg >= 0 && args[(size_t) limitArg] >= 0)
                {
                    if (constants.count (args[(size_t) limitArg]) == 0)
                        failAt (where, fr ("Il faut un nombre fixe ici."));
                    seconds = constants[args[(size_t) limitArg]] * 0.001;
                }
                else if (constants.count (args[1]) > 0)
                    seconds = constants[args[1]] * 0.001;
                m.seconds = juce::jlimit (0.001, delayDefault, seconds);
            }
            const bool needsQ = f.op == opLowpass || f.op == opHighpass || f.op == opBandpass || f.op == opNotch;
            if (needsQ && args[2] < 0)
                args[2] = constant (0.7071);
            for (auto& a : args)
                if (a < 0)
                    a = constant (0.0);
            const int r = emit (f.op, f.weight, args[0], args[1], args[2], args[3]);
            if (f.state)
                target->back().s = p.numStates++;
            if (f.memory)
                target->back().m = memory (m);
            return r;
        }
        failAt (where, fr ("Fonction inconnue : ") + n);
    }

    int inlineCall (const UserFunction& f, const std::vector<int>& args, int where)
    {
        if ((int) args.size() != f.args.size())
            failAt (where, fr ("Nombre de valeurs attendu par cette fonction : ") + juce::String (f.args.size()));
        if (++inlineDepth > maxInline)
            failAt (where, fr ("Une fonction ne peut pas s'appeler elle-même."));

        Scope mine;
        for (int i = 0; i < f.args.size(); ++i)                 // des copies : la fonction peut les modifier
            mine[f.args[i]] = emit (opSet, 1, args[(size_t) i]);
        auto* outerScope = local;
        auto* outerReturn = returned;
        const int back = pos;
        int result = -1;
        local = &mine;
        returned = &result;
        pos = f.body;
        block();
        local = outerScope;
        returned = outerReturn;
        pos = back;
        --inlineDepth;
        return result >= 0 ? result : constant (0.0);
    }

    Program p;
    std::vector<Token> tokens;
    std::vector<Instr>* target = nullptr;
    int pos = 0, nextReg = 0, depth = 0, inlineDepth = 0, work = 0;
    Scope globals;
    Scope* local = nullptr;
    int* returned = nullptr;
    std::map<int, double> constants;
    std::map<double, int> byValue;
    std::map<juce::String, int> buffers;
    std::map<juce::String, UserFunction> userFunctions;
    std::set<juce::String> assigned, locked;
};

//==============================================================================
// Execute un programme traduit. Toute la memoire est reservee dans prepare() : rien n'est alloue pendant le son.
class Machine
{
public:
    explicit Machine (Program prog) : program (std::move (prog)) {}

    const Program& getProgram() const { return program; }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        regs.assign ((size_t) juce::jmax (1, program.numRegisters), 0.0);
        states.assign ((size_t) program.numStates, State());
        lines.resize (program.memories.size());
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const auto& m = program.memories[i];
            lines[i].data.assign ((size_t) (m.samples > 0 ? m.samples : (int) std::ceil (m.seconds * fs) + 8), 0.0f);
        }
        smoothing = 1.0 - std::exp (-1.0 / (0.012 * fs));
        reset();
    }

    void reset()
    {
        std::fill (regs.begin(), regs.end(), 0.0);
        std::fill (states.begin(), states.end(), State());
        for (size_t i = 0; i < states.size(); ++i)
            states[i].seed = (juce::uint32) (i * 7919 + 12345);
        for (auto& l : lines)
        {
            std::fill (l.data.begin(), l.data.end(), 0.0f);
            l.pos = 0;
        }
        for (auto& [r, v] : program.initial)
            regs[(size_t) r] = v;
        regs[(size_t) program.sr] = fs;
        samples = 0;
        snap = true;
        run (program.start);
    }

    // targets : valeur voulue de chaque reglage, dans l'ordre du programme.
    void process (float* left, float* right, int n, const std::vector<double>& targets)
    {
        const size_t np = program.params.size();
        for (int i = 0; i < n; ++i)
        {
            for (size_t k = 0; k < np; ++k)
            {
                auto& v = regs[(size_t) program.params[k].reg];
                const bool jumps = snap || ! program.params[k].choices.isEmpty() || program.params[k].toggle;
                v = jumps || std::abs (targets[k] - v) < 1.0e-9 ? targets[k] : v + (targets[k] - v) * smoothing;
            }
            snap = false;
            regs[(size_t) program.left] = left[i];
            regs[(size_t) program.right] = right[i];
            regs[(size_t) program.time] = (double) samples++ / fs;
            run (program.code);

            const double l = regs[(size_t) program.left], r = regs[(size_t) program.right];
            if (std::abs (l) < 1.0e4 && std::abs (r) < 1.0e4)       // faux aussi pour un resultat invalide
            {
                left[i] = (float) l;
                right[i] = (float) r;
            }
            else
            {
                left[i] = right[i] = 0.0f;                          // le calcul s'emballe : on repart de zero
                resetQuickly();
            }
        }
    }

private:
    struct State
    {
        double v[12] {};
        juce::uint32 seed = 1;
        bool ready = false;
    };
    struct Line { std::vector<float> data; int pos = 0; };

    // Remise a zero sans vider les longues memoires d'un coup (elles sont seulement assainies a la lecture).
    void resetQuickly()
    {
        for (auto& r : regs)
            if (! (std::abs (r) < 1.0e4))
                r = 0.0;
        for (auto& [r, v] : program.initial)
            regs[(size_t) r] = v;
        regs[(size_t) program.sr] = fs;
        for (auto& s : states)
        {
            const auto seed = s.seed;
            s = State();
            s.seed = seed;
        }
        snap = true;
    }

    static float store (double v) { return std::abs (v) < 1.0e4 ? (float) v : 0.0f; }

    static double tap (const Line& l, double samplesBack)
    {
        const int size = (int) l.data.size();
        const double d = juce::jlimit (0.0, (double) size - 2.0, std::isfinite (samplesBack) ? samplesBack : 0.0);
        const int whole = (int) d;
        const double f = d - whole;
        int a = l.pos - whole;
        if (a < 0) a += size;
        int b = a - 1;
        if (b < 0) b += size;
        return l.data[(size_t) a] * (1.0 - f) + l.data[(size_t) b] * f;
    }
    static void push (Line& l, double v)
    {
        if (++l.pos >= (int) l.data.size()) l.pos = 0;
        l.data[(size_t) l.pos] = store (v);
    }

    double coefficient (State& s, int slot, double ms)             // vitesse d'un lissage, recalculee seulement si le temps change
    {
        if (! s.ready || s.v[slot] != ms)
        {
            s.v[slot] = ms;
            s.v[slot + 1] = ms <= 0.01 || ! std::isfinite (ms) ? 1.0 : 1.0 - std::exp (-1000.0 / (juce::jmin (ms, 60000.0) * fs));
        }
        return s.v[slot + 1];
    }

    // Filtre a variables d'etat (stable meme quand la frequence bouge vite).
    double filter (Op op, State& s, double x, double freq, double q, double db)
    {
        auto* v = s.v;
        if (! s.ready || v[2] != freq || v[3] != q || v[4] != db)
        {
            v[2] = freq; v[3] = q; v[4] = db;
            s.ready = true;
            const double f = juce::jlimit (5.0, 0.48 * fs, std::isfinite (freq) ? freq : 1000.0);
            double qq = juce::jlimit (0.05, 60.0, std::isfinite (q) ? q : 0.7071);
            if (op == opLowShelf || op == opHighShelf) qq = 0.7071;
            const double A = std::pow (10.0, juce::jlimit (-60.0, 60.0, std::isfinite (db) ? db : 0.0) / 40.0);
            double g = std::tan (juce::MathConstants<double>::pi * f / fs), k = 1.0 / qq;
            double m0 = 0.0, m1 = 0.0, m2 = 0.0;
            switch (op)
            {
                case opLowpass:   m2 = 1.0; break;
                case opHighpass:  m0 = 1.0; m1 = -k; m2 = -1.0; break;
                case opBandpass:  m1 = k; break;
                case opNotch:     m0 = 1.0; m1 = -k; break;
                case opPeak:      k /= A; m0 = 1.0; m1 = k * (A * A - 1.0); break;
                case opLowShelf:  g /= std::sqrt (A); m0 = 1.0; m1 = k * (A - 1.0); m2 = A * A - 1.0; break;
                default:          g *= std::sqrt (A); m0 = A * A; m1 = k * (1.0 - A) * A; m2 = 1.0 - A * A; break;
            }
            v[5] = 1.0 / (1.0 + g * (g + k));
            v[6] = g * v[5];
            v[7] = g * v[6];
            v[8] = m0; v[9] = m1; v[10] = m2;
        }
        const double v3 = x - v[1];
        const double v1 = v[5] * v[0] + v[6] * v3;
        const double v2 = v[1] + v[6] * v[0] + v[7] * v3;
        v[0] = 2.0 * v1 - v[0];
        v[1] = 2.0 * v2 - v[1];
        return v[8] * x + v[9] * v1 + v[10] * v2;
    }

    double phase (State& s, double freq, double offset)            // avance un oscillateur ; renvoie sa position 0..1
    {
        const double now = s.v[0];
        const double next = now + finite (freq) / fs;
        s.v[0] = next - std::floor (next);
        const double p = now + finite (offset);
        return p - std::floor (p);
    }

    void run (const std::vector<Instr>& code)
    {
        auto* r = regs.data();
        const int n = (int) code.size();
        for (int pc = 0; pc < n; ++pc)
        {
            const auto& i = code[(size_t) pc];
            const double a = r[i.a], b = r[i.b];
            double out = 0.0;
            switch (i.op)
            {
                case opSet: out = a; break;
                case opAdd: out = a + b; break;
                case opSub: out = a - b; break;
                case opMul: out = a * b; break;
                case opJump: pc = i.s - 1; continue;
                case opJumpIfZero: if (a == 0.0) pc = i.s - 1; continue;

                case opNoise:
                {
                    auto& s = states[(size_t) i.s];
                    s.seed = s.seed * 1664525u + 1013904223u;
                    out = (double) (juce::int32) s.seed / 2147483648.0;
                    break;
                }
                case opSine:     out = std::sin (juce::MathConstants<double>::twoPi * phase (states[(size_t) i.s], a, b)); break;
                case opSaw:      out = 2.0 * phase (states[(size_t) i.s], a, b) - 1.0; break;
                case opSquare:   out = phase (states[(size_t) i.s], a, b) < 0.5 ? 1.0 : -1.0; break;
                case opTriangle: out = 1.0 - 4.0 * std::abs (phase (states[(size_t) i.s], a, b + 0.25) - 0.5); break;

                case opSmooth:
                {
                    auto& s = states[(size_t) i.s];
                    const double k = coefficient (s, 1, b);
                    if (! s.ready)
                        s.v[0] = a;
                    s.ready = true;
                    out = s.v[0] += (a - s.v[0]) * k;
                    break;
                }
                case opFollow:
                {
                    auto& s = states[(size_t) i.s];
                    const double up = coefficient (s, 1, b), down = coefficient (s, 3, r[i.c]);
                    s.ready = true;
                    const double x = std::abs (a);
                    out = s.v[0] += (x - s.v[0]) * (x > s.v[0] ? up : down);
                    break;
                }
                case opHold:
                {
                    auto& s = states[(size_t) i.s];
                    s.v[1] += juce::jlimit (0.0, 1.0, finite (b) / fs);
                    if (! s.ready || s.v[1] >= 1.0)
                    {
                        s.v[1] -= std::floor (s.v[1]);
                        s.v[0] = a;
                        s.ready = true;
                    }
                    out = s.v[0];
                    break;
                }
                case opOnePole:
                {
                    auto& s = states[(size_t) i.s];
                    if (! s.ready || s.v[1] != b)
                    {
                        s.v[1] = b;
                        s.v[2] = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jlimit (0.0, 0.49 * fs, finite (b)) / fs);
                        s.ready = true;
                    }
                    out = s.v[0] += (a - s.v[0]) * s.v[2];
                    break;
                }
                case opDcBlock:
                {
                    auto& s = states[(size_t) i.s];
                    out = a - s.v[0] + 0.9985 * s.v[1];
                    s.v[0] = a;
                    s.v[1] = out;
                    break;
                }
                case opLowpass: case opHighpass: case opBandpass: case opNotch:
                    out = filter (i.op, states[(size_t) i.s], a, b, r[i.c], 0.0);
                    break;
                case opPeak:
                    out = filter (i.op, states[(size_t) i.s], a, b, r[i.c], r[i.e]);
                    break;
                case opLowShelf: case opHighShelf:
                    out = filter (i.op, states[(size_t) i.s], a, b, 0.7071, r[i.c]);
                    break;

                case opDelay:
                {
                    auto& l = lines[(size_t) i.m];
                    push (l, a);
                    out = tap (l, b * 0.001 * fs);
                    break;
                }
                case opComb:
                {
                    auto& l = lines[(size_t) i.m];
                    out = tap (l, b * 0.001 * fs - 1.0);
                    push (l, a + out * juce::jlimit (-0.999, 0.999, finite (r[i.c])));
                    break;
                }
                case opAllpass:
                {
                    auto& l = lines[(size_t) i.m];
                    const double g = juce::jlimit (-0.98, 0.98, finite (r[i.c]));
                    const double old = tap (l, b * 0.001 * fs - 1.0);
                    const double in = a - g * old;
                    push (l, in);
                    out = old + g * in;
                    break;
                }
                case opPitch:                                      // deux lectures qui se relaient dans une memoire de 60 ms
                {
                    auto& s = states[(size_t) i.s];
                    auto& l = lines[(size_t) i.m];
                    push (l, a);
                    const double window = 0.06 * fs;
                    const double ratio = std::pow (2.0, juce::jlimit (-48.0, 48.0, finite (b)) / 12.0);
                    s.v[0] += (1.0 - ratio) / window;
                    s.v[0] -= std::floor (s.v[0]);
                    const double p2 = s.v[0] < 0.5 ? s.v[0] + 0.5 : s.v[0] - 0.5;
                    const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * s.v[0]);
                    out = tap (l, s.v[0] * window) * w + tap (l, p2 * window) * (1.0 - w);
                    break;
                }
                case opRead:
                {
                    const auto& l = lines[(size_t) i.m];
                    out = l.data[index (a, l)];
                    break;
                }
                case opWrite:
                {
                    auto& l = lines[(size_t) i.m];
                    l.data[index (a, l)] = store (b);
                    continue;
                }
                default: out = pure (i.op, a, b, r[i.c]); break;
            }
            r[i.d] = std::abs (out) < 1.0e-30 ? 0.0 : out;
        }
    }

    static size_t index (double v, const Line& l)
    {
        const double size = (double) l.data.size();
        if (! (std::abs (v) < 1.0e12))
            return 0;
        const double w = std::floor (v) - size * std::floor (std::floor (v) / size);
        return (size_t) juce::jlimit (0.0, size - 1.0, w);
    }

    Program program;
    std::vector<double> regs;
    std::vector<State> states;
    std::vector<Line> lines;
    double fs = 48000.0, smoothing = 1.0;
    juce::int64 samples = 0;
    bool snap = true;
};
} // namespace script

//==============================================================================
// Un bloc dont le son est decrit par du code.
class ScriptModule : public ModuleBase
{
public:
    // translated : les noms du code sont en francais et passent par la table de traduction (briques fournies avec le logiciel).
    ScriptModule (const juce::String& title, const juce::String& kind, const juce::String& code, bool translated)
        : ModuleBase (title, Role::effect, Family::fx), kindText (kind.toStdString()), machine (script::Compiler::compile (code))
    {
        auto shown = [translated] (const juce::String& s) { return translated ? fr (s.toRawUTF8()) : s; };
        for (auto& p : program().params)
        {
            const juce::ParameterID id { p.id, 1 };
            juce::RangedAudioParameter* made = nullptr;
            if (p.toggle)
            {
                made = new juce::AudioParameterChoice (id, shown (p.label), { fr ("Désactivé"), fr ("Activé") }, p.def > 0.5 ? 1 : 0);
            }
            else if (! p.choices.isEmpty())
            {
                juce::StringArray items;
                for (auto& c : p.choices)
                    items.add (shown (c));
                made = new juce::AudioParameterChoice (id, shown (p.label), items, (int) p.def);
            }
            else
            {
                juce::NormalisableRange<float> range ((float) p.lo, (float) p.hi);
                if (p.logarithmic)
                    range.setSkewForCentre ((float) std::sqrt (p.lo * p.hi));
                made = new juce::AudioParameterFloat (id, shown (p.label), range, (float) p.def, juce::AudioParameterFloatAttributes().withLabel (p.unit));
            }
            addParameter (made);
            params.push_back (made);
        }
        targets.assign (params.size(), 0.0);
    }

    const char* kindId() const override { return kindText.c_str(); }
    const script::Program& program() const { return machine.getProgram(); }
    double getTailLengthSeconds() const override { return 2.0; }

    void prepareToPlay (double sampleRate, int) override
    {
        if (program().ok)
        {
            readTargets();
            machine.prepare (sampleRate);
        }
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        if (program().ok && buffer.getNumChannels() >= 2)
        {
            readTargets();
            machine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, targets);
        }
        raisePeak (peak, buffer.getMagnitude (0, n));
    }

private:
    void readTargets()
    {
        for (size_t i = 0; i < params.size(); ++i)
            targets[i] = params[i]->convertFrom0to1 (params[i]->getValue());
    }

    std::string kindText;
    script::Machine machine;
    std::vector<juce::RangedAudioParameter*> params;
    std::vector<double> targets;
};

} // namespace pb
