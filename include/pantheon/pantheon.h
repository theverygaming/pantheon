#pragma once
#include <map>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <utility>
#include <array>
#include <optional>
#include <string>
#include <queue>
#include <random>
#include <pantheon/pantheon_opcodes.h>

class Pantheon {
public:
    Pantheon();
    Pantheon(const Pantheon &other);

    void reset();

    void erase_and_randomize(std::mt19937 &randgen);

    void mutate(
        std::mt19937 &randgen,
        // functions
        double add_funcs, // probability one random function will be added
        double remove_funcs, // probablity one random function will be removed
        double dupe_funcs, // probablity one random function will be duplicated
        // groups of instructions (which is most likely the size of 1, so single instrs)
        double add_sections, // probability per-instruction one new section will be added
        double remove_sections, // probability per-instruction one section will be removed
        double dupe_sections, // probability per-instruction one section will be duplicated
        double swap_sections, // probability per-instruction one section will be swapped with another
        double move_sections, // probability per-instruction one section will be moved to another spot within the same function
        // single instructions
        double bit_mutate_instrs // probability per-bit (in each instr in each function) that it will flip (note that depending on the opcode there's a lot of inactive bits, but if the opcode flips they may become active)
    );

    void mutate_default(std::mt19937 &randgen, double multiplier = 1.0); // default mutation parameters, multiplier != 1.0 can be specified to increase/decrease mutation rates in general

    size_t ninstrs();

    void text_in(const char *in);
    std::string text_out();

    // if this returns != 0 the VM got stuck (with return value of n given instructions remaining).
    unsigned long run(unsigned long n);
private:
    static const size_t word_bits = 64;
    typedef uint64_t word_t;
    typedef int64_t sword_t;
    typedef unsigned int funcid_t;

    struct instr {
        PantheonOpcode opc;
        union {
            word_t imm1x;
            uint8_t reg1x;
            struct {
                uint8_t rega;
                uint8_t regb;
            } reg2x;
            struct {
                uint8_t rega;
                uint8_t regb;
                uint8_t regc;
            } reg3x;
            struct {
                uint8_t reg;
                word_t imm;
            } reg1ximm;
        } arg;
    };

    struct func_ref {
        std::vector<struct instr> *func;
        size_t ip;
    };

    std::map<funcid_t, std::vector<struct instr>> funcs;

    static const size_t n_regs = 8;
    static const size_t max_call_depth = 1000;
    static const size_t max_value_stack_depth_per_call = 1000;
    static const size_t max_args_stack_depth = 10;
    static const size_t max_return_stack_depth = 10;

    static const size_t max_fn_size = 500;

    inline size_t get_reg(uint8_t regn) {
        return regn % n_regs;
    }

    struct {
        std::vector<struct instr> *func;
        size_t ip;
        word_t regs[n_regs];
    } exec_state;

    void to_entry();

    void insert_rand_func(std::mt19937 &randgen, funcid_t id);

    size_t get_value_stack_base_offset();

    std::vector<word_t> stack_value; // value stack. Local to each function (cannot be popped/peeked beyond the point it was at at function entry)
    std::optional<word_t> value_pop();
    std::optional<word_t> value_peek(word_t offset);
    void value_push(word_t word);

    std::vector<word_t> stack_args; // argument stack. All contents are pushed to the normal value stack on a call. Cleared on return.
    void args_push(word_t word);

    std::vector<word_t> stack_return; // return stack. All contents are pushed to the normal value stack on a return. Cleared on call.
    void return_push(word_t word);

    std::vector<std::pair<struct func_ref, size_t>> stack_call; // function ref and top of stack at call time. The stack cannot be touched by anything beyond call/return instrs
    bool do_call(word_t func);
    bool do_return();

    static const size_t mem_page_max = UINT16_MAX;
    static const size_t mem_word_count_per_page = 1024;
    std::map<uint16_t, std::array<word_t, mem_word_count_per_page>> memshort; // the key is a page index, and each page contains mem_word_count_per_page words.
    std::optional<word_t> memshort_read(word_t addr, word_t offset);
    void memshort_write(word_t addr, word_t offset, word_t value);

    // TODO: long-term memory, probably based on a 64-bit key that is matched by similarity, so the _closest_ match is returned. We could even tell the VM how close the match was...

    std::optional<size_t> find_closest_opcode(PantheonOpcode opc, bool forward);

    std::queue<char> buf_text_in;
    std::string buf_text_out;
};
