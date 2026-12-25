#include <cstdlib>
#include <cstring>
#include <numeric>
#include <cmath>
#include <pantheon/pantheon.h>

Pantheon::Pantheon() {}

Pantheon::Pantheon(const Pantheon &other) {
    funcs = other.funcs;

    reset();
}

void Pantheon::reset() {
    to_entry();
    memset(exec_state.regs, 0, sizeof(exec_state.regs));
    stack_value.clear();
    stack_args.clear();
    stack_return.clear();
    stack_call.clear();
    memshort.clear();
    std::queue<char>().swap(buf_text_in); // easiest way to clear a queue apparently
    buf_text_out.clear();
}

void Pantheon::to_entry() {
    if (funcs.size() == 0) {
        exec_state.func = nullptr;
        return;
    }
    // since funcs is ordered by key, we start off with the lowest key as entry.
    exec_state.func = &funcs.begin()->second;
    exec_state.ip = 0;
}

void Pantheon::insert_rand_func(std::mt19937 &randgen, funcid_t id) {
    funcs[id] = {};
    int ninstrs = std::uniform_int_distribution<int>{1, max_fn_size}(randgen);
    std::uniform_int_distribution<uint8_t> randb(0, 255);
    for (int i = 0; i < ninstrs; i++) {
        struct instr inst;
        for (size_t j = 0; j < sizeof(inst); j++) {
            ((uint8_t *)&inst)[j] = randb(randgen);
        }
        funcs[id].push_back(inst);
    }
}

void Pantheon::erase_and_randomize(std::mt19937 &randgen) {
    funcs.clear();
    int nfuncs = std::uniform_int_distribution<int>{1, 10}(randgen);
    for (int i = 0; i < nfuncs; i++) {
        insert_rand_func(randgen, i);
    }

    reset();
}

void Pantheon::mutate(
    std::mt19937 &randgen,
    // functions
    double add_funcs,
    double remove_funcs,
    double dupe_funcs,
    // groups of instructions (which might go down to the size of 1, so single instrs)
    double add_sections,
    double remove_sections,
    double dupe_sections,
    double swap_sections,
    double move_sections,
    // single instructions
    double bit_mutate_instrs
) {
    add_funcs = std::clamp(add_funcs, 0.0, 1.0);
    remove_funcs = std::clamp(remove_funcs, 0.0, 1.0);
    dupe_funcs = std::clamp(dupe_funcs, 0.0, 1.0);
    add_sections = std::clamp(add_sections, 0.0, 1.0);
    remove_sections = std::clamp(remove_sections, 0.0, 1.0);
    dupe_sections = std::clamp(dupe_sections, 0.0, 1.0);
    swap_sections = std::clamp(swap_sections, 0.0, 1.0);
    move_sections = std::clamp(move_sections, 0.0, 1.0);
    bit_mutate_instrs = std::clamp(bit_mutate_instrs, 0.0, 1.0);

    std::uniform_real_distribution<double> distuniform(0.0, 1.0);

    auto gen_func_id = [this](){
        // find the first available id, prefer filling gaps
        // goes down to look for gaps and takes the first gap it can find, if
        // none found choose highest id + 1
        funcid_t curr = funcs.rbegin()->first;
        for (auto it = funcs.rbegin(); it != funcs.rend(); it++) {
            if (it->first != curr) {
                return curr;
            }
            if (curr == 0) {
                break;
            }
            curr--;
        }
        return funcs.rbegin()->first + 1;
    };

    // add_funcs
    if (distuniform(randgen) < add_funcs) {
        insert_rand_func(randgen, gen_func_id());
    }

    // remove_funcs
    // do not remove any if only one left!
    if (funcs.size() > 1 && distuniform(randgen) < remove_funcs) {
        size_t idx = std::uniform_int_distribution<size_t>{0, funcs.size() - 1}(randgen);
        funcs.erase(std::next(funcs.begin(), idx));
    }

    // dupe_funcs
    if (distuniform(randgen) < dupe_funcs) {
        size_t idx = std::uniform_int_distribution<size_t>{0, funcs.size() - 1}(randgen);
        funcs[gen_func_id()] = std::next(funcs.begin(), idx)->second;
    }

    std::geometric_distribution<size_t> secsize(0.5);
    std::uniform_int_distribution<uint8_t> randb(0, 255);
    // add_sections
    for (auto it = funcs.begin(); it != funcs.end(); it++) {
        size_t nm = std::binomial_distribution<size_t>{it->second.size(), add_sections}(randgen);
        for (size_t ip = 0; ip < nm; ip++) {
            size_t n = secsize(randgen) + 1;

            // avoid exceeding max_fn_size
            if (it->second.size() + n > max_fn_size) {
                continue;
            }

            size_t idx = std::uniform_int_distribution<size_t>{0, it->second.size()}(randgen);

            it->second.insert(it->second.begin() + idx, n, {});

            for (size_t i = idx; i < idx + n; i++) {
                for (size_t j = 0; j < sizeof(it->second[i]); j++) {
                    ((uint8_t *)&it->second[i])[j] = randb(randgen);
                }
            }
        }
    }

    // remove_sections
    for (auto it = funcs.begin(); it != funcs.end(); it++) {
        size_t nm = std::binomial_distribution<size_t>{it->second.size(), remove_sections}(randgen);
        for (size_t i = 0; i < nm; i++) {
            size_t n = std::min(secsize(randgen) + 1, it->second.size());
            // if the func would be empty after we remove we won't!
            if (it->second.size() - n == 0) {
                continue;
            }
            size_t idx = std::uniform_int_distribution<size_t>{0, it->second.size() - n}(randgen);
            it->second.erase(it->second.begin() + idx, it->second.begin() + idx + n);
        }
    }

    // dupe_sections
    for (auto it = funcs.begin(); it != funcs.end(); it++) {
        size_t nm = std::binomial_distribution<size_t>{it->second.size(), dupe_sections}(randgen);
        for (size_t i = 0; i < nm; i++) {
            size_t n = std::min(secsize(randgen) + 1, it->second.size());

            // avoid exceeding max_fn_size
            if (it->second.size() + n > max_fn_size) {
                continue;
            }

            size_t idxsrc = std::uniform_int_distribution<size_t>{0, it->second.size() - n}(randgen);
            size_t idxdst = std::uniform_int_distribution<size_t>{0, it->second.size()}(randgen);

            std::vector src(it->second.begin() + idxsrc, it->second.begin() + idxsrc + n);
            it->second.insert(it->second.begin() + idxdst, src.begin(), src.end());
        }
    }

    // swap_sections
    for (auto it = funcs.begin(); it != funcs.end(); it++) {
        size_t nm = std::binomial_distribution<size_t>{it->second.size(), swap_sections}(randgen);
        for (size_t i = 0; i < nm; i++) {
            size_t n = std::min(secsize(randgen) + 1, it->second.size());
            size_t idxa = std::uniform_int_distribution<size_t>{0, it->second.size() - n}(randgen);
            size_t idxb = std::uniform_int_distribution<size_t>{0, it->second.size() - n}(randgen);
            // fuck this :3
            if (idxa == idxb) {
                continue;
            }
            if (idxb < idxa) {
                size_t tmp = idxb;
                idxb = idxa;
                idxa = tmp;
            }
            n = std::min(n, idxb - idxa); // prevent overlap

            std::swap_ranges(it->second.begin() + idxa, it->second.begin() + idxa + n, it->second.begin() + idxb);
        }
    }

    // move_sections
    for (auto it = funcs.begin(); it != funcs.end(); it++) {
        size_t nm = std::binomial_distribution<size_t>{it->second.size(), move_sections}(randgen);
        for (size_t i = 0; i < nm; i++) {
            size_t n = std::min(secsize(randgen) + 1, it->second.size());
            size_t idxsrc = std::uniform_int_distribution<size_t>{0, it->second.size() - n}(randgen);
            size_t idxdst = std::uniform_int_distribution<size_t>{0, it->second.size() - n}(randgen);
            // fuck this :3
            if (idxsrc == idxdst) {
                continue;
            }

            if (idxsrc > idxdst) {
                std::rotate(it->second.begin() + idxdst, it->second.begin() + idxsrc, it->second.begin() + idxsrc + n);
            } else {
                std::rotate(it->second.begin() + idxsrc, it->second.begin() + idxsrc + n, it->second.begin() + idxdst + n);
            }
        }
    }

    // bit_mutate_instrs
    for (auto it = funcs.begin(); it != funcs.end(); it++) {
        size_t n = std::binomial_distribution<size_t>{it->second.size() * sizeof(struct instr) * 8, bit_mutate_instrs}(randgen);
        std::uniform_int_distribution<size_t> didx(0, it->second.size() - 1);
        std::uniform_int_distribution<size_t> didxb(0, (sizeof(struct instr) * 8) - 1);
        for (size_t i = 0; i < n; i++) {
            size_t idx = didx(randgen);
            size_t idxb = didxb(randgen);
            ((uint8_t *)&it->second[idx])[idxb / 8] ^= 1 << (idxb % 8);
        }
    }

    // after mutate we MUST always reset (the start fn could have been deleted)
    reset();
}

void Pantheon::mutate_default(std::mt19937 &randgen, double multiplier) {
    double secmut_scale = 4.0 / std::sqrt(ninstrs());
    double bitmut = 2.0 / std::sqrt(ninstrs() * sizeof(struct instr) * 8);
    mutate(
        randgen,
        0.02 * multiplier, // add_funcs
        0.03 * multiplier, // remove_funcs
        0.01 * multiplier, // dupe_funcs
        0.03 * secmut_scale * multiplier, // add_sections
        0.04 * secmut_scale * multiplier, // remove_sections
        0.03 * secmut_scale * multiplier, // dupe_sections
        0.03 * secmut_scale * multiplier, // swap_sections
        0.03 * secmut_scale * multiplier, // move_sections
        bitmut * multiplier // bit_mutate_instrs
    );
}

size_t Pantheon::ninstrs() {
    return std::accumulate(funcs.begin(), funcs.end(), 0, [](size_t acc, auto fn){
        return acc + fn.second.size();
    });
}

void Pantheon::text_in(const char *in) {
    while (*in) {
        buf_text_in.push(*in);
        in++;
    }
}

std::string Pantheon::text_out() {
    std::string ret = buf_text_out;
    buf_text_out.clear();
    return ret;
}

unsigned long Pantheon::run(unsigned long n) {
    if (exec_state.func == nullptr) {
        return n;
    }
    for (; n > 0; n--) {
        // can we read the next instr?
        if (exec_state.ip >= exec_state.func->size()) {
            break;
        }
        struct instr *inst = &(*exec_state.func)[exec_state.ip];
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wswitch-enum"
        switch (inst->opc) {
            case PantheonOpcode::MOV: {
                exec_state.regs[get_reg(inst->arg.reg2x.rega)] = exec_state.regs[get_reg(inst->arg.reg2x.regb)];
                break;
            }
            case PantheonOpcode::MOVIMM: {
                exec_state.regs[get_reg(inst->arg.reg1ximm.reg)] = inst->arg.reg1ximm.imm;
                break;
            }
            case PantheonOpcode::STORE: {
                auto val = value_pop();
                if (val.has_value()) {
                    memshort_write(exec_state.regs[get_reg(inst->arg.reg2x.rega)], exec_state.regs[get_reg(inst->arg.reg2x.regb)], val.value());
                }
                break;
            }
            case PantheonOpcode::STOREREG: {
                memshort_write(exec_state.regs[get_reg(inst->arg.reg3x.rega)], exec_state.regs[get_reg(inst->arg.reg3x.regb)], exec_state.regs[get_reg(inst->arg.reg3x.regc)]);
                break;
            }
            case PantheonOpcode::LOAD: {
                auto val = memshort_read(exec_state.regs[get_reg(inst->arg.reg2x.rega)], exec_state.regs[get_reg(inst->arg.reg2x.regb)]);
                if (val.has_value()) {
                    value_push(val.value());
                }
                break;
            }
            case PantheonOpcode::LOADREG: {
                auto val = memshort_read(exec_state.regs[get_reg(inst->arg.reg3x.rega)], exec_state.regs[get_reg(inst->arg.reg3x.regb)]);
                if (val.has_value()) {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = val.value();
                }
                break;
            }
            case PantheonOpcode::PUSH: {
                value_push(exec_state.regs[get_reg(inst->arg.reg1x)]);
                break;
            }
            case PantheonOpcode::POP: {
                auto val = value_pop();
                if (val.has_value()) {
                    exec_state.regs[get_reg(inst->arg.reg1x)] = val.value();
                }
                break;
            }
            case PantheonOpcode::PEEKIMM: {
                auto val = value_peek(inst->arg.reg1ximm.imm);
                if (val.has_value()) {
                    exec_state.regs[get_reg(inst->arg.reg1ximm.reg)] = val.value();
                }
                break;
            }
            case PantheonOpcode::PEEKREG: {
                auto val = value_peek(exec_state.regs[get_reg(inst->arg.reg2x.rega)]);
                if (val.has_value()) {
                    exec_state.regs[get_reg(inst->arg.reg2x.regb)] = val.value();
                }
                break;
            }
            case PantheonOpcode::PUSHARG: {
                args_push(exec_state.regs[get_reg(inst->arg.reg1x)]);
                break;
            }
            case PantheonOpcode::PUSHRETURN: {
                return_push(exec_state.regs[get_reg(inst->arg.reg1x)]);
                break;
            }
            case PantheonOpcode::ADD: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] + exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                break;
            }
            case PantheonOpcode::SUB: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] - exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                break;
            }
            case PantheonOpcode::MUL: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] * exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                break;
            }
            case PantheonOpcode::DIV: {
                if (exec_state.regs[get_reg(inst->arg.reg3x.regb)] != 0) {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] / exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                } else {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = 0;
                }
                break;
            }
            case PantheonOpcode::AND: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] & exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                break;
            }
            case PantheonOpcode::OR: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] | exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                break;
            }
            case PantheonOpcode::NOT: {
                exec_state.regs[get_reg(inst->arg.reg2x.regb)] = ~exec_state.regs[get_reg(inst->arg.reg2x.rega)];
                break;
            }
            case PantheonOpcode::NAND: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = ~(exec_state.regs[get_reg(inst->arg.reg3x.rega)] & exec_state.regs[get_reg(inst->arg.reg3x.regb)]);
                break;
            }
            case PantheonOpcode::NOR: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = ~(exec_state.regs[get_reg(inst->arg.reg3x.rega)] | exec_state.regs[get_reg(inst->arg.reg3x.regb)]);
                break;
            }
            case PantheonOpcode::XOR: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] ^ exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                break;
            }
            case PantheonOpcode::XNOR: {
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = ~(exec_state.regs[get_reg(inst->arg.reg3x.rega)] ^ exec_state.regs[get_reg(inst->arg.reg3x.regb)]);
                break;
            }
            case PantheonOpcode::ROTL: {
                word_t value = exec_state.regs[get_reg(inst->arg.reg3x.rega)];
                word_t n = exec_state.regs[get_reg(inst->arg.reg3x.regb)] % word_bits;
                // Source - https://stackoverflow.com/a/10134877
                // Posted by Eric J., modified by community. See post 'Timeline' for change history
                // Retrieved 2026-12-20, License - CC BY-SA 3.0
                if ((n &= word_bits - 1) == 0) {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = value;
                } else {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = (value << n) | (value >> (word_bits - n));
                }
                break;
            }
            case PantheonOpcode::ROTR: {
                word_t value = exec_state.regs[get_reg(inst->arg.reg3x.rega)];
                word_t n = exec_state.regs[get_reg(inst->arg.reg3x.regb)] % word_bits;
                // Source - https://stackoverflow.com/a/10134877
                // Posted by Eric J., modified by community. See post 'Timeline' for change history
                // Retrieved 2026-12-20, License - CC BY-SA 3.0
                if ((n &= word_bits - 1) == 0) {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = value;
                } else {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = (value >> n) | (value << (word_bits - n));
                }
                break;
            }
            case PantheonOpcode::SHL: {
                word_t n = exec_state.regs[get_reg(inst->arg.reg3x.regb)] % word_bits;
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] << n;
                break;
            }
            case PantheonOpcode::SHR: {
                word_t n = exec_state.regs[get_reg(inst->arg.reg3x.regb)] % word_bits;
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] >> n;
                break;
            }
            case PantheonOpcode::SAR: {
                word_t n = exec_state.regs[get_reg(inst->arg.reg3x.regb)] % word_bits;
                // Source - https://stackoverflow.com/a/76495064
                // Posted by Kevin H. Patterson, modified by community. See post 'Timeline' for change history
                // Retrieved 2026-12-22, License - CC BY-SA 4.0
                exec_state.regs[get_reg(inst->arg.reg3x.regc)] = (exec_state.regs[get_reg(inst->arg.reg3x.rega)] >> n) | -((exec_state.regs[get_reg(inst->arg.reg3x.rega)] & (1llu << (word_bits - 1))) >> n);
                break;
            }
            case PantheonOpcode::MOD: {
                if (exec_state.regs[get_reg(inst->arg.reg3x.regb)] != 0) {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = exec_state.regs[get_reg(inst->arg.reg3x.rega)] % exec_state.regs[get_reg(inst->arg.reg3x.regb)];
                } else {
                    exec_state.regs[get_reg(inst->arg.reg3x.regc)] = 0;
                }
                break;
            }
            case PantheonOpcode::CALLIMM: {
                if (do_call(inst->arg.imm1x)) {
                    continue; // skip the ip increment below
                }
                break;
            }
            case PantheonOpcode::CALLREG: {
                if (do_call(exec_state.regs[get_reg(inst->arg.reg1x)])) {
                    continue; // skip the ip increment below
                }
                break;
            }
            case PantheonOpcode::RETURN: {
                if (do_return()) {
                    continue; // skip the ip increment below
                }
                break;
            }
            case PantheonOpcode::JMPIMM: {
                if (exec_state.func->size() > inst->arg.imm1x) {
                    exec_state.ip = inst->arg.imm1x;
                    continue; // skip the ip increment below
                }
                break;
            }
            case PantheonOpcode::JMPREG: {
                if (exec_state.func->size() > exec_state.regs[get_reg(inst->arg.reg1x)]) {
                    exec_state.ip = exec_state.regs[get_reg(inst->arg.reg1x)];
                    continue; // skip the ip increment below
                }
                break;
            }
            case PantheonOpcode::LOOPINF: {
                // nothing to do here (this is pretty much just a marker). We always enter the loop
                break;
            }
            case PantheonOpcode::LOOPREG: {
                if (exec_state.regs[get_reg(inst->arg.reg1x)] == 0) {
                    auto ip = find_closest_opcode(PantheonOpcode::ENDLOOP, true);
                    if (ip.has_value()) {
                        exec_state.ip = ip.value() + 1; // (skip the ENDLOOP, we don't wanna continue looping!)
                        continue; // skip the ip increment below
                    }
                    // no end? oh well! Execute the loop again
                    break;
                }
                exec_state.regs[get_reg(inst->arg.reg1x)]--;
                break;
            }
            case PantheonOpcode::BREAK: {
                auto ip = find_closest_opcode(PantheonOpcode::ENDLOOP, true);
                if (ip.has_value()) {
                    exec_state.ip = ip.value() + 1; // (skip the ENDLOOP, we don't wanna continue looping!)
                    continue; // skip the ip increment below
                }
                // no end? oh well! Execute the loop again
                break;
            }
            case PantheonOpcode::CONTINUE: // fallthrough
            case PantheonOpcode::ENDLOOP: {
                auto ip = find_closest_opcode(PantheonOpcode::LOOPINF, false);
                if (ip.has_value()) {
                    exec_state.ip = ip.value();
                    continue; // skip the ip increment below
                }
                ip = find_closest_opcode(PantheonOpcode::LOOPREG, false);
                if (ip.has_value()) {
                    exec_state.ip = ip.value();
                    continue; // skip the ip increment below
                }
                // no loop? whatever, just go on
                break;
            }
            case PantheonOpcode::IF: {
                auto val = value_pop();
                if (val.has_value() && val.value() != 0) {
                    break;
                }
                auto ip = find_closest_opcode(PantheonOpcode::ENDIF, true);
                if (ip.has_value()) {
                    exec_state.ip = ip.value() + 1; // (skip the ENDIF, it does nothing anyway)
                    continue; // skip the ip increment below
                }
                // no endif? oh well! We'll just continue execution then!
                break;
            }
            case PantheonOpcode::IFREG: {
                if (exec_state.regs[get_reg(inst->arg.reg1x)] != 0) {
                    break;
                }
                auto ip = find_closest_opcode(PantheonOpcode::ENDIF, true);
                if (ip.has_value()) {
                    exec_state.ip = ip.value() + 1; // (skip the ENDIF, it does nothing anyway)
                    continue; // skip the ip increment below
                }
                // no endif? oh well! We'll just continue execution then!
                break;
            }
            case PantheonOpcode::ENDIF: {
                // nothing to do.
                break;
            }
            case PantheonOpcode::TIN: {
                word_t val = 0;
                for (size_t i = 0; !buf_text_in.empty() && i < word_bits; i += 8) {
                    word_t x = (uint8_t)buf_text_in.front();
                    buf_text_in.pop();
                    val |= x << i;
                }
                exec_state.regs[get_reg(inst->arg.reg1x)] = val;
                break;
            }
            case PantheonOpcode::TOUT: {
                word_t val = exec_state.regs[get_reg(inst->arg.reg1x)];
                for (size_t i = 0; i < word_bits; i += 8) {
                    char c = (val >> i) & 0xFF;
                    if (c == 0) {
                        break;
                    }
                    buf_text_out.push_back(c);
                }
                break;
            }
            case PantheonOpcode::NOP: // fallthrough
            // anything else is NOP
            default: {}
        }
#pragma GCC diagnostic pop
        exec_state.ip++;
    }
    return n;
}

size_t Pantheon::get_value_stack_base_offset() {
    if (stack_call.size() == 0) {
        return 0;
    }
    return stack_call.back().second;
}

std::optional<Pantheon::word_t> Pantheon::value_pop() {
    size_t base = get_value_stack_base_offset();
    if (stack_value.size() == base) {
        return {};
    }
    word_t back = stack_value.back();
    stack_value.pop_back();
    return back;
}

std::optional<Pantheon::word_t> Pantheon::value_peek(Pantheon::word_t offset) {
    if (offset > max_value_stack_depth_per_call) {
        return {};
    }
    size_t base = get_value_stack_base_offset();
    ssize_t base_offs = ((ssize_t)(stack_value.size() - base) - 1) - offset;
    if (base_offs < 0) {
        return {};
    }
    return stack_value[base+base_offs];
}

void Pantheon::value_push(Pantheon::word_t word) {
    size_t base = get_value_stack_base_offset();
    if (stack_value.size() - base >= max_value_stack_depth_per_call) {
        return;
    }
    stack_value.push_back(word);
}

void Pantheon::args_push(Pantheon::word_t word) {
    if (stack_args.size() >= max_args_stack_depth) {
        return;
    }
    stack_args.push_back(word);
}

void Pantheon::return_push(Pantheon::word_t word) {
    if (stack_return.size() >= max_return_stack_depth) {
        return;
    }
    stack_return.push_back(word);
}

bool Pantheon::do_call(word_t func) {
    if (stack_call.size() == max_call_depth) {
        stack_args.clear();
        stack_return.clear();
        return false;
    }

    auto it = funcs.find(func);
    if (it == funcs.end()) {
        stack_args.clear();
        stack_return.clear();
        return false;
    }

    stack_call.push_back({
        {exec_state.func, exec_state.ip},
        stack_value.size(),
    });

    exec_state.func = &it->second;
    exec_state.ip = 0;

    for (size_t i = 0; i < stack_args.size(); i++) {
        value_push(stack_args[i]);
    }
    stack_args.clear();
    stack_return.clear();
    return true;
}

bool Pantheon::do_return() {
    if (stack_call.size() == 0) {
        stack_return.clear();
        stack_args.clear();
        return false;
    }

    exec_state.func = stack_call.back().first.func;
    exec_state.ip = stack_call.back().first.ip;
    stack_value.resize(stack_call.back().second);
    stack_call.pop_back();

    for (size_t i = 0; i < stack_return.size(); i++) {
        value_push(stack_return[i]);
    }
    stack_return.clear();
    stack_args.clear();
    return true;
}

std::optional<Pantheon::word_t> Pantheon::memshort_read(Pantheon::word_t addr, Pantheon::word_t offset) {
    if (addr >= mem_page_max) {
        return {};
    }
    if (offset >= mem_word_count_per_page) {
        return {};
    }
    auto it = memshort.find(addr);
    if (it != memshort.end()) {
        return it->second[offset];
    }
    // on random reads we don't insert anything. Newly inserted stuff is always zeroed so we can safely return zero!
    return 0;
}

void Pantheon::memshort_write(Pantheon::word_t addr, Pantheon::word_t offset, Pantheon::word_t value) {
    if (addr >= mem_page_max) {
        return;
    }
    if (offset >= mem_word_count_per_page) {
        return;
    }
    // if it doesn't exist already will add the key and zeroed array (and then set our element), if it does will just set the array element!
    memshort[addr][offset] = value;
}

std::optional<size_t> Pantheon::find_closest_opcode(PantheonOpcode opc, bool forward) {
    int inc = forward ? 1 : -1;
    // NOTE: this works perfectly well even if i becomes -1 since that'll be a large unsigned value which the i < size check will catch :)
    for (size_t i = exec_state.ip; i < exec_state.func->size(); i += inc) {
        if ((*exec_state.func)[i].opc == opc) {
            return i;
        }
    }
    return {};
}
