#include "SoundMap.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace dko::SoundMap
{
namespace
{
    constexpr int   envelopeFrames = 8;
    constexpr float floorDb        = -60.0f;   // comme l'empreinte : valeur stockée 0 = −60 dB
    constexpr float stepsPerDb     = 4.0f;
    constexpr float closenessScale = 1.2f;     // distance qui donne ~37 % de ressemblance
    constexpr int   reducedDims    = 8;        // dimensions gardées pour chercher les voisins de la carte
    constexpr int   mapNeighbours  = 10;
    constexpr int   iterations     = 300;

    float dbOf (juce::uint8 v)  { return v / stepsPerDb + floorDb; }

    // Petit nombre pseudo-aléatoire mais fixe, pour départager deux sons identiques.
    float jitter (int i, int salt)
    {
        auto h = (juce::uint32) (i * 2654435761u) ^ (juce::uint32) (salt * 40503u + 0x9e3779b9u);
        h ^= h >> 15;  h *= 2246822519u;  h ^= h >> 13;
        return (float) (h & 0xffff) / 65535.0f - 0.5f;
    }

    // Deux axes principaux (ACP) d'un nuage de portraits, par itérations de puissance.
    std::vector<std::vector<float>> principalAxes (const std::vector<std::vector<float>>& rows, int dims, int count)
    {
        std::vector<double> cov ((size_t) (dims * dims), 0.0);

        for (const auto& r : rows)
            for (int a = 0; a < dims; ++a)
                for (int b = 0; b < dims; ++b)
                    cov[(size_t) (a * dims + b)] += (double) r[(size_t) a] * r[(size_t) b];

        std::vector<std::vector<float>> axes;

        for (int c = 0; c < count; ++c)
        {
            std::vector<double> v ((size_t) dims);
            for (int a = 0; a < dims; ++a)
                v[(size_t) a] = 1.0 + 0.1 * a + jitter (a, c);

            for (int step = 0; step < 100; ++step)
            {
                std::vector<double> next ((size_t) dims, 0.0);
                for (int a = 0; a < dims; ++a)
                    for (int b = 0; b < dims; ++b)
                        next[(size_t) a] += cov[(size_t) (a * dims + b)] * v[(size_t) b];

                // On retire les axes déjà trouvés.
                for (const auto& axis : axes)
                {
                    double dot = 0.0;
                    for (int a = 0; a < dims; ++a) dot += next[(size_t) a] * axis[(size_t) a];
                    for (int a = 0; a < dims; ++a) next[(size_t) a] -= dot * axis[(size_t) a];
                }

                double norm = 0.0;
                for (auto x : next) norm += x * x;
                norm = std::sqrt (norm);

                if (norm < 1.0e-12)
                    break;

                for (int a = 0; a < dims; ++a)
                    v[(size_t) a] = next[(size_t) a] / norm;
            }

            axes.emplace_back (v.begin(), v.end());
        }

        return axes;
    }

    float dot (const std::vector<float>& a, const std::vector<float>& b)
    {
        float s = 0.0f;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i)
            s += a[i] * b[i];
        return s;
    }
}

std::vector<float> describe (const SoundInfo& info)
{
    const auto frames = info.numFrames();

    if (frames == 0)
        return {};

    std::vector<float> d ((size_t) descriptorSize, 0.0f);
    const auto& fp = info.fingerprint;
    constexpr auto per = Fingerprint::valuesPerFrame;

    // 1. Couleur du son : moyenne des bandes, pondérée par l'énergie de chaque tranche.
    float maxDb = floorDb;
    for (int f = 0; f < frames; ++f)
        maxDb = juce::jmax (maxDb, dbOf (fp[(size_t) (f * per)]));

    double totalWeight = 0.0;
    std::vector<double> bands ((size_t) Fingerprint::numBands, 0.0);

    for (int f = 0; f < frames; ++f)
    {
        const auto w = std::pow (10.0, (dbOf (fp[(size_t) (f * per)]) - maxDb) / 10.0);
        totalWeight += w;

        for (int b = 0; b < Fingerprint::numBands; ++b)
            bands[(size_t) b] += w * dbOf (fp[(size_t) (f * per + 1 + b)]);
    }

    double mean = 0.0;
    for (auto& b : bands)
    {
        b /= juce::jmax (1.0e-9, totalWeight);
        mean += b;
    }
    mean /= Fingerprint::numBands;

    // Volume retiré, 10 dB = 1 unité, et un peu moins de poids que l'enveloppe (16 valeurs contre 8).
    for (int b = 0; b < Fingerprint::numBands; ++b)
        d[(size_t) b] = (float) ((bands[(size_t) b] - mean) / 10.0) * 0.7f;

    // 2. Forme : volume des 8 premières tranches (370 ms) par rapport à la plus forte.
    for (int f = 0; f < envelopeFrames; ++f)
    {
        const auto db = f < frames ? dbOf (fp[(size_t) (f * per)]) : floorDb;
        d[(size_t) (Fingerprint::numBands + f)] = (juce::jmax (floorDb, db - maxDb)) / 10.0f;
    }

    // 3. Longueur : en octaves au-dessus de 50 ms (un son 2× plus long = +1).
    d[(size_t) descriptorSize - 1] = (float) std::log2 (juce::jmax (0.01, info.activeDuration) / 0.05) * 0.8f;

    return d;
}

float distance (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size() || a.empty())
        return 1.0e9f;

    float s = 0.0f;
    for (size_t i = 0; i < a.size(); ++i)
        s += (a[i] - b[i]) * (a[i] - b[i]);

    return std::sqrt (s) / 3.0f;
}

float closeness (float d)
{
    return 100.0f * std::exp (-d / closenessScale);
}

std::vector<Neighbour> nearest (const std::vector<std::vector<float>>& portraits, int target, int k)
{
    if (target < 0 || target >= (int) portraits.size() || portraits[(size_t) target].empty() || k <= 0)
        return {};

    std::vector<std::pair<float, int>> all;
    all.reserve (portraits.size());

    for (int i = 0; i < (int) portraits.size(); ++i)
        if (i != target && ! portraits[(size_t) i].empty())
            all.push_back ({ distance (portraits[(size_t) target], portraits[(size_t) i]), i });

    const auto count = juce::jmin (k, (int) all.size());
    std::partial_sort (all.begin(), all.begin() + count, all.end());

    std::vector<Neighbour> out;
    for (int i = 0; i < count; ++i)
        out.push_back ({ all[(size_t) i].second, closeness (all[(size_t) i].first) });

    return out;
}

std::vector<Point> layout (const std::vector<std::vector<float>>& portraits,
                           std::function<bool()> shouldStop,
                           std::function<void (float)> progress)
{
    const auto total = (int) portraits.size();
    std::vector<Point> out ((size_t) total);

    std::vector<int> ids;   // sons avec un portrait
    for (int i = 0; i < total; ++i)
        if ((int) portraits[(size_t) i].size() == descriptorSize)
            ids.push_back (i);

    const auto n = (int) ids.size();
    const auto stop = [&] { return shouldStop && shouldStop(); };
    const auto report = [&] (float p) { if (progress) progress (p); };

    if (n == 0)
        return out;

    if (n == 1)
    {
        out[(size_t) ids[0]] = { 0.5f, 0.5f, true };
        return out;
    }

    // Portraits centrés.
    std::vector<float> centre ((size_t) descriptorSize, 0.0f);
    for (auto i : ids)
        for (int a = 0; a < descriptorSize; ++a)
            centre[(size_t) a] += portraits[(size_t) i][(size_t) a] / (float) n;

    std::vector<std::vector<float>> rows;
    rows.reserve ((size_t) n);
    for (auto i : ids)
    {
        auto r = portraits[(size_t) i];
        for (int a = 0; a < descriptorSize; ++a)
            r[(size_t) a] -= centre[(size_t) a];
        rows.push_back (std::move (r));
    }

    // Version réduite à 8 dimensions : assez pour trouver les voisins, bien plus rapide.
    const auto axes = principalAxes (rows, descriptorSize, reducedDims);
    std::vector<float> reduced ((size_t) (n * reducedDims));
    for (int p = 0; p < n; ++p)
        for (int a = 0; a < reducedDims; ++a)
            reduced[(size_t) (p * reducedDims + a)] = dot (rows[(size_t) p], axes[(size_t) a]);

    // Départ : les deux axes principaux, ramenés au carré unité.
    std::vector<float> x ((size_t) n), y ((size_t) n);
    {
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
        for (int p = 0; p < n; ++p)
        {
            x[(size_t) p] = reduced[(size_t) (p * reducedDims)];
            y[(size_t) p] = reduced[(size_t) (p * reducedDims + 1)];
            minX = juce::jmin (minX, x[(size_t) p]);  maxX = juce::jmax (maxX, x[(size_t) p]);
            minY = juce::jmin (minY, y[(size_t) p]);  maxY = juce::jmax (maxY, y[(size_t) p]);
        }

        const auto sx = maxX - minX > 1.0e-6f ? 1.0f / (maxX - minX) : 0.0f;
        const auto sy = maxY - minY > 1.0e-6f ? 1.0f / (maxY - minY) : 0.0f;
        const auto spread = 0.5f / std::sqrt ((float) n);

        for (int p = 0; p < n; ++p)
        {
            x[(size_t) p] = (x[(size_t) p] - minX) * sx + spread * jitter (p, 1);
            y[(size_t) p] = (y[(size_t) p] - minY) * sy + spread * jitter (p, 2);
        }
    }

    // Voisins de chaque son (recherche complète, sur la version réduite).
    const auto k = juce::jmin (mapNeighbours, n - 1);
    std::vector<int> neighbours ((size_t) (n * k));
    {
        std::vector<std::pair<float, int>> row ((size_t) (n - 1));

        for (int p = 0; p < n; ++p)
        {
            if ((p & 63) == 0)
            {
                if (stop()) return {};
                report (0.6f * (float) p / (float) n);
            }

            const auto* rp = &reduced[(size_t) (p * reducedDims)];
            int c = 0;

            for (int q = 0; q < n; ++q)
            {
                if (q == p) continue;
                const auto* rq = &reduced[(size_t) (q * reducedDims)];
                float s = 0.0f;
                for (int a = 0; a < reducedDims; ++a)
                    s += (rp[a] - rq[a]) * (rp[a] - rq[a]);
                row[(size_t) c++] = { s, q };
            }

            std::partial_sort (row.begin(), row.begin() + k, row.end());
            for (int j = 0; j < k; ++j)
                neighbours[(size_t) (p * k + j)] = row[(size_t) j].second;
        }
    }

    // Placement par ressorts : chaque son attire ses voisins, tous se repoussent
    // quand ils sont trop serrés (grille pour ne regarder que les points proches).
    const auto spacing = 1.0f / std::sqrt ((float) n);
    const auto springLength = spacing * 0.8f;
    const auto radius = spacing * 1.2f;
    const auto cells = juce::jlimit (1, 2048, (int) std::ceil (2.0f / radius));
    std::vector<float> dx ((size_t) n), dy ((size_t) n);
    std::vector<int> cellStart, cellItems ((size_t) n), cellOf ((size_t) n);

    for (int it = 0; it < iterations; ++it)
    {
        if ((it & 7) == 0)
        {
            if (stop()) return {};
            report (0.6f + 0.4f * (float) it / iterations);
        }

        std::fill (dx.begin(), dx.end(), 0.0f);
        std::fill (dy.begin(), dy.end(), 0.0f);

        for (int p = 0; p < n; ++p)
            for (int j = 0; j < k; ++j)
            {
                const auto q = neighbours[(size_t) (p * k + j)];
                const auto ex = x[(size_t) q] - x[(size_t) p], ey = y[(size_t) q] - y[(size_t) p];
                const auto len = std::sqrt (ex * ex + ey * ey) + 1.0e-9f;
                const auto f = 0.05f * (len - springLength) / len;
                dx[(size_t) p] += ex * f;  dy[(size_t) p] += ey * f;
                dx[(size_t) q] -= ex * f;  dy[(size_t) q] -= ey * f;
            }

        // Grille couvrant [-0.5, 1.5].
        cellStart.assign ((size_t) (cells * cells + 1), 0);
        for (int p = 0; p < n; ++p)
        {
            const auto cx = juce::jlimit (0, cells - 1, (int) ((x[(size_t) p] + 0.5f) / 2.0f * cells));
            const auto cy = juce::jlimit (0, cells - 1, (int) ((y[(size_t) p] + 0.5f) / 2.0f * cells));
            cellOf[(size_t) p] = cy * cells + cx;
            ++cellStart[(size_t) cellOf[(size_t) p] + 1];
        }
        for (size_t c = 1; c < cellStart.size(); ++c)
            cellStart[c] += cellStart[c - 1];
        {
            auto fill = cellStart;
            for (int p = 0; p < n; ++p)
                cellItems[(size_t) fill[(size_t) cellOf[(size_t) p]]++] = p;
        }

        for (int p = 0; p < n; ++p)
        {
            const auto cx = cellOf[(size_t) p] % cells, cy = cellOf[(size_t) p] / cells;

            for (int oy = -1; oy <= 1; ++oy)
                for (int ox = -1; ox <= 1; ++ox)
                {
                    const auto gx = cx + ox, gy = cy + oy;
                    if (gx < 0 || gy < 0 || gx >= cells || gy >= cells) continue;
                    const auto c = gy * cells + gx;

                    for (int s = cellStart[(size_t) c]; s < cellStart[(size_t) c + 1]; ++s)
                    {
                        const auto q = cellItems[(size_t) s];
                        if (q <= p) continue;

                        auto ex = x[(size_t) q] - x[(size_t) p], ey = y[(size_t) q] - y[(size_t) p];
                        auto len = std::sqrt (ex * ex + ey * ey);

                        if (len >= radius) continue;

                        if (len < 1.0e-7f)   // deux sons au même endroit : on les écarte d'un rien
                        {
                            ex = jitter (p * 31 + q, it) * 1.0e-3f;
                            ey = jitter (q * 17 + p, it) * 1.0e-3f;
                            len = std::sqrt (ex * ex + ey * ey) + 1.0e-9f;
                        }

                        const auto f = 0.25f * (radius - len) / len;
                        dx[(size_t) p] -= ex * f;  dy[(size_t) p] -= ey * f;
                        dx[(size_t) q] += ex * f;  dy[(size_t) q] += ey * f;
                    }
                }
        }

        // Pas maximal qui diminue au fil des tours, et légère gravité vers le centre.
        const auto maxStep = spacing * (2.0f * (1.0f - (float) it / iterations) + 0.05f);

        for (int p = 0; p < n; ++p)
        {
            auto mx = dx[(size_t) p] + (0.5f - x[(size_t) p]) * 0.002f;
            auto my = dy[(size_t) p] + (0.5f - y[(size_t) p]) * 0.002f;
            const auto len = std::sqrt (mx * mx + my * my);

            if (len > maxStep)
            {
                mx *= maxStep / len;
                my *= maxStep / len;
            }

            x[(size_t) p] += mx;
            y[(size_t) p] += my;
        }
    }

    // 3.0 : plus aucune zone vide. La densité est rendue régulière sur toute la surface
    // (égalisation par rangs, d'abord sur chaque axe, puis par bandes), sans changer l'ordre des
    // points dans chaque bande : les voisins restent voisins. Le carré obtenu est ensuite
    // arrondi en disque, comme un nuage compact. Petit nombre de sons : même traitement.
    if (n > 1)
    {
        std::vector<int> order ((size_t) n);
        const auto equalise = [&] (std::vector<float>& v, const std::vector<int>& members, float amount)
        {
            auto sorted = members;
            std::stable_sort (sorted.begin(), sorted.end(), [&v] (int a, int b) { return v[(size_t) a] < v[(size_t) b]; });
            const auto m = (int) sorted.size();
            for (int r = 0; r < m; ++r)
            {
                const auto target = ((float) r + 0.5f) / (float) m;
                auto& value = v[(size_t) sorted[(size_t) r]];
                value += (target - value) * amount;
            }
        };

        std::iota (order.begin(), order.end(), 0);
        equalise (x, order, 1.0f);
        equalise (y, order, 1.0f);

        // Bandes : dans chaque bande horizontale, on régularise x ; dans chaque bande verticale, y.
        const auto bands = juce::jlimit (1, 24, (int) std::sqrt ((double) n / 12.0));
        for (int pass = 0; pass < 4 && bands > 1; ++pass)
        {
            for (int axis = 0; axis < 2; ++axis)
            {
                auto& along = axis == 0 ? y : x;   // la bande est choisie selon cet axe…
                auto& fix   = axis == 0 ? x : y;   // …et cet axe est régularisé dedans
                std::iota (order.begin(), order.end(), 0);
                std::stable_sort (order.begin(), order.end(), [&along] (int a, int b) { return along[(size_t) a] < along[(size_t) b]; });
                for (int b = 0; b < bands; ++b)
                {
                    const auto from = (size_t) ((long long) n * b / bands), to = (size_t) ((long long) n * (b + 1) / bands);
                    const std::vector<int> members (order.begin() + (long) from, order.begin() + (long) to);
                    equalise (fix, members, 0.7f);
                }
                equalise (fix, order, 1.0f);
            }
        }

        // Carré [0,1]² → disque (répartition gardée à peu près régulière).
        for (int p = 0; p < n; ++p)
        {
            const auto u = x[(size_t) p] * 2.0f - 1.0f, v = y[(size_t) p] * 2.0f - 1.0f;
            x[(size_t) p] = u * std::sqrt (juce::jmax (0.0f, 1.0f - v * v * 0.5f));
            y[(size_t) p] = v * std::sqrt (juce::jmax (0.0f, 1.0f - u * u * 0.5f));
        }
    }

    // Recadrage dans [0,04 ; 0,96], proportions gardées.
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (int p = 0; p < n; ++p)
    {
        minX = juce::jmin (minX, x[(size_t) p]);  maxX = juce::jmax (maxX, x[(size_t) p]);
        minY = juce::jmin (minY, y[(size_t) p]);  maxY = juce::jmax (maxY, y[(size_t) p]);
    }

    const auto size = juce::jmax (maxX - minX, maxY - minY, 1.0e-6f);
    const auto offX = (1.0f - (maxX - minX) / size) * 0.5f, offY = (1.0f - (maxY - minY) / size) * 0.5f;

    for (int p = 0; p < n; ++p)
        out[(size_t) ids[(size_t) p]] = { 0.04f + 0.92f * ((x[(size_t) p] - minX) / size + offX),
                                          0.04f + 0.92f * ((y[(size_t) p] - minY) / size + offY),
                                          true };

    report (1.0f);
    return out;
}
} // namespace dko::SoundMap
