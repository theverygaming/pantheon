#pragma once
#include <map>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <utility>
#include <pantheon/pantheon_opcodes.h>

class Pantheon {
public:
    Pantheon() {
        erase_and_randomize();
        reset();
    }

    void reset() {
        to_entry();
    }

    void erase_and_randomize() {
        funcs.clear();
    }

    void run(unsigned long n) {
        for (; n > 0; n--) {
            
        }
    }
private:
    typedef uint64_t word_t;
    
    struct func_ref {
        unsigned int func;
        size_t ip;
    };

    struct instr {
        PantheonOpcode opc;
        union {
            uint8_t x;
            uint16_t y;
            struct {
                uint16_t a;
                uint16_t b;
            } argsx;
            struct func_ref fnref;
        } arg;
    };

    std::map<unsigned int, std::vector<struct instr>> funcs;
    std::map<uint16_t, word_t[1024]> memshort; // the key is a page index, and each page contains 1024 words.
    // TODO: long-term memory, probably based on a 64-bit key that is matched by similarity, so the _closest_ match is returned. We could even tell the VM how close the match was...
    std::vector<word_t> stack_value; // value stack. Local to each function (cannot be popped/peeked beyond the point it was at at function entry)
    std::vector<word_t> stack_value_args; // argument stack. All contents are pushed to the normal value stack on a call. Cleared on return.
    std::vector<word_t> stack_value_return; // return stack. All contents are pushed to the normal value stack on a return. Cleared on call.
    std::vector<std::pair<struct func_ref, size_t>> stack_call; // function ref and top of stack at call time. The stack cannot be touched by anything beyond call/return instrs

    struct {
        std::vector<struct instr> *func;
        size_t ip;
    } exec_state;

    void to_entry() {
        // since funcs is ordered by key, we start off with the lowest key as entry.
        exec_state.func = &funcs.begin()->second;
        exec_state.ip = 0;
    }
};
