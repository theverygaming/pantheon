#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <thread>
#include <pantheon/pantheon.h>

std::pair<double, bool> score(Pantheon &p) {
    p.run(1000);
    std::string out = p.text_out();
    double score = 0.0;

    std::string out_expected = "hello world!";

    // say something! half a point for each letter towards the goal
    score += std::min(out.size(), out_expected.size()) * 0.5;

    for (size_t i = 0; i < out.size() && i < out_expected.size(); i++) {
        // hamming distance
        int hdist = __builtin_popcount((uint8_t)out[i] ^ (uint8_t)out_expected[i]);
        score += (8 - hdist) / 8.0;
        if (out[i] == out_expected[i]) {
            score += 1;
        }
    }

    // encourage zero-termination
    if (out.size() > out_expected.size()) {
        // hamming dist (no XOR cuz XOR with 0 is nonsensical :P)
        int hdist = __builtin_popcount((uint8_t)out[out_expected.size()]);
        score += (8 - hdist) / 8.0;
    } else if (out.size() == out_expected.size()) {
        score += 1.0; // full points for properly terminating!
    }

    score += 2.0 / (1.0 + std::sqrt(std::abs((double)out.size() - (double)out_expected.size())));

    return {score, out == out_expected};
}

int main(int argc, const char **argv) {
    // FIXME: get from cmdline arg
    unsigned int workers = 12;
    unsigned int jobs_per_worker = 10;

    std::random_device randdev;
    std::mt19937 randgen(randdev());

    Pantheon current;
    current.erase_and_randomize(randgen);
    auto x = score(current);
    if (x.second) {
        printf("current was right first try?? Woag\n");
        return 0;
    }
    double current_score = x.first;

    std::vector<Pantheon> candidates(workers * jobs_per_worker);
    std::vector<std::pair<double, bool>> scores(workers * jobs_per_worker, {0.0, false});

    for (unsigned int generation = 1; ; generation++) {
        std::vector<std::thread> worker_threads;

        for (unsigned int i = 0; i < workers; i++) {
            worker_threads.emplace_back([generation](unsigned int ibase, unsigned int jobs, std::vector<Pantheon> &candidates, std::vector<std::pair<double, bool>> &scores, Pantheon &current){
                std::random_device randdev;
                std::mt19937 randgen(randdev());
                for (unsigned int i = 0; i < jobs; i++) {
                    candidates[ibase + i] = current;
                }
                for (unsigned int i = 0; i < jobs; i++) {
                    candidates[ibase + i].mutate_default(randgen);
                }
                for (unsigned int i = 0; i < jobs; i++) {
                    scores[ibase + i] = score(candidates[ibase + i]);
                }
            }, i * jobs_per_worker, jobs_per_worker, std::ref(candidates), std::ref(scores), std::ref(current));
        }

        for (size_t i = 0; i < worker_threads.size(); i++) {
            worker_threads[i].join();
        }

        size_t best_idx = 0;
        for (size_t i = 0; i < scores.size(); i++) {
            if (scores[i].first > scores[best_idx].first || (scores[i].first == scores[best_idx].first && candidates[i].ninstrs() < candidates[best_idx].ninstrs())) {
                best_idx = i;
            }
        }

        // done?
        if (std::any_of(scores.begin(), scores.end(), [](const auto &x){ return x.second; })) {
            printf("done! (in %u generations)\n", generation);
            return 0;
        }

        // NOTE: what didn't seem work and actually only made things worse (which kinda surprised me):
        // - check if the score only got worse and then do not set current
        // - if the scores are equal, only set current if the new ninstrs is fewer

        current = candidates[best_idx];
        current_score = scores[best_idx].first;
        current.reset();
        current.run(1000);
        printf("generation %u, score %f, %zu instrs, out: '%s'\n", generation, current_score, current.ninstrs(), current.text_out().c_str());
        fflush(stdout);
    }
    return 0;
}
