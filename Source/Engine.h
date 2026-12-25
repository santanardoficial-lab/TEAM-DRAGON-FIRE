// Motor de composicion (C++ puro, sin interfaz)
#pragma once
#include <vector>
#include <random>
#include <algorithm>
#include <cmath>

struct Note { int part, pitch; double start, len; int vel; };   // tiempos en negras
enum Part { Melody, Chords, Bass, Harmony };
struct Settings { int key, scale, genre, bars, complexity, octaves; float density, swing, human, vel, rhythmVar, length, repeat; };

struct Genre { const char* name; const char* steps; int bpm; };  // 16 semicorcheas: x = fuerte, o = opcional
static const Genre genres[] = {
 {"Trap","x..o..x.o.x...oo",140},{"Drill","x..x..x...x..x.o",142},{"Reggaetón","x..x..x.x..x..x.",95},
 {"Dembow dominicano","x..xo.x.x..xo.xo",118},{"Hip Hop","x.....x.o.x..o..",90},{"R&B","x...o..x..o.x...",75},
 {"Afrobeat","x..x.o..x.x..o.x",105},{"Dancehall","x..x..o.x..x..o.",100},{"EDM","x.x.x.xox.x.x.xo",128},
 {"House","..x...x...x.o.x.",124},{"Techno","x.oxx.oxx.oxx.ox",132},{"Pop","x.x...x.x.o.x...",110},
 {"Cinematic","x.......x...o...",80},{"Orquestal","x...x...x.x.x...",92},{"Melódico","x.o.x..ox.o.x.o.",100},
 {"Experimental","x.o..x.o.ox..o.x",115}};

static const std::vector<int> scales[] = {
 {0,2,4,5,7,9,11},{0,2,3,5,7,8,10},{0,2,3,5,7,8,11},{0,2,3,5,7,9,11},{0,1,3,5,7,8,10},
 {0,2,3,5,7,9,10},{0,2,4,6,7,9,11},{0,2,4,5,7,9,10},{0,2,4,7,9},{0,3,5,6,7,10}};

// grado (puede ser negativo o mayor que la escala) -> nota MIDI
inline int degreeToPitch (const std::vector<int>& sc, int key, int degree, int base)
{
    const int n = (int) sc.size();
    const int oct = (int) std::floor (degree / (double) n);
    return base + key + oct * 12 + sc[(size_t) (degree - oct * n)];
}

inline std::vector<Note> compose (const Settings& s, unsigned seed)
{
    std::mt19937 rng (seed);
    auto rnd = [&] { return std::uniform_real_distribution<float> (0.f, 1.f) (rng); };
    auto pick = [&] (int n) { return (int) (rng() % (unsigned) n); };

    const auto& sc = scales[s.scale];
    const int n = (int) sc.size();

    // progresion de 4 acordes, uno por compas, segun la escala
    static const int progs7[][4] = {{0,5,2,6},{0,3,4,0},{0,5,3,4},{0,6,5,4},{0,3,6,2}};
    static const int progsN[][4] = {{0,3,2,0},{0,2,3,1},{0,4,3,0}};
    int prog[4];
    { const int p = pick (n == 7 ? 5 : 3); for (int i = 0; i < 4; ++i) prog[i] = n == 7 ? progs7[p][i] : progsN[p][i]; }

    const char* pat = genres[s.genre].steps;
    const float extra = 0.04f * (float) s.complexity;
    std::vector<Note> out, motif;   // motif = frase de 2 compases que se desarrolla
    int degree = n;

    auto velocity = [&] (bool accent) {
        const int v = (int) (s.vel * 127.f) + (accent ? 10 : -6) + (int) ((rnd() - .5f) * 30.f * s.human);
        return std::max (1, std::min (127, v));
    };
    auto timing = [&] (int step) {
        double t = step * 0.25;
        if (step % 2 == 1) t += s.swing * 0.12;
        t += (rnd() - .5f) * 0.05 * s.human;
        return std::max (0.0, t);
    };

    for (int bar = 0; bar < s.bars; ++bar)
    {
        const int chord = prog[bar % 4];
        const bool last = bar == s.bars - 1;

        // MELODIA: introduccion, desarrollo, variacion y resolucion
        const bool reuse = bar >= 2 && (bar % 4) < 2 && rnd() < 0.4f + 0.55f * s.repeat;
        std::vector<int> onsets;
        for (int st = 0; st < 16; ++st)
        {
            float p = pat[st] == 'x' ? 0.55f + s.density * 0.45f : pat[st] == 'o' ? s.density * 0.7f : s.density * s.density * 0.25f + extra * s.density;
            p += (rnd() - .5f) * s.rhythmVar * 0.6f;
            if (st == 0 || rnd() < p) onsets.push_back (st);
        }
        if (reuse)
        {
            for (auto m : motif)
                if ((int) (m.start / 4.0) == bar % 2)
                {
                    m.start += (bar - bar % 2) * 4.0;
                    out.push_back (m);
                }
        }
        else
        {
            for (size_t i = 0; i < onsets.size(); ++i)
            {
                const int st = onsets[i];
                const int next = i + 1 < onsets.size() ? onsets[i + 1] : 16;
                if (st % 4 == 0)
                {   // tiempo fuerte: nota del acorde mas cercana
                    int best = chord;
                    for (int o = -1; o <= 3; ++o)
                        for (int t : {0, 2, 4})
                        {
                            const int c = chord + t + o * n;
                            if (std::abs (c - degree) + (c == degree ? 2 : 0) < std::abs (best - degree) + (best == degree ? 2 : 0)) best = c;
                        }
                    degree = best;
                }
                else
                {   // paso conjunto; saltos pequenos segun complejidad
                    const int leap = rnd() < 0.1f + extra * 1.5f ? 2 + pick (1 + s.complexity / 2) : 1;
                    degree += rnd() < 0.5f ? -leap : leap;
                }
                degree = std::max (0, std::min (n * s.octaves, degree));
                if (last && i + 1 == onsets.size()) degree = n;   // resolucion a la tonica

                const double len = std::max (0.2, (next - st) * 0.25 * (0.4 + 0.6 * s.length));
                Note note { Melody, degreeToPitch (sc, s.key, degree, 60), bar * 4.0 + timing (st), len, velocity (st % 4 == 0) };
                if (s.complexity == 4 && rnd() < 0.08f) note.pitch += 1;   // solo "Experimental" sale de escala
                out.push_back (note);
                if (bar < 2) motif.push_back (note);
            }
        }

        // ACORDES, BAJO y ARMONIA comparten la progresion
        for (int t = 0; t < (s.complexity >= 2 ? 4 : 3); ++t)
            out.push_back ({ Chords, degreeToPitch (sc, s.key, chord + t * 2, 48), bar * 4.0, 3.9, velocity (false) });
        for (size_t i = 0; i < onsets.size(); ++i)
            if (pat[onsets[i]] == 'x')
                out.push_back ({ Bass, degreeToPitch (sc, s.key, chord + (i > 0 && rnd() < 0.2f ? 4 : 0), 36),
                                 bar * 4.0 + timing (onsets[i]), 0.45, velocity (true) });
    }
    // armonia: una tercera diatonica bajo cada nota de la melodia
    const auto melodyCount = out.size();
    for (size_t i = 0; i < melodyCount; ++i)
    {
        Note h = out[i];
        if (h.part != Melody) continue;
        for (int d = -n; d < n * 5; ++d)
            if (degreeToPitch (sc, s.key, d, 60) >= h.pitch) { h.pitch = degreeToPitch (sc, s.key, d - 2, 60); break; }
        h.part = Harmony; h.vel = std::max (1, h.vel - 20);
        out.push_back (h);
    }
    return out;
}
