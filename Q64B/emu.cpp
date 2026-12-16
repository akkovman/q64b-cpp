#include "fixed.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>
#include <algorithm>
#include <cctype>

constexpr uint64_t MB = 1024 * 1024;
constexpr uint64_t FLASH_SIZE = 8 * MB, PSRAM_SIZE = 32 * MB, SRAM_SIZE = 2 * MB;
constexpr uint64_t STACK_BASE = SRAM_SIZE - MB / 2;  // heap: 0..1.5 MB
constexpr uint64_t FLASH_BASE = 0x80000000;          // PC >= this: code in Flash
constexpr uint64_t MAX_LABELS = 4096;
constexpr uint64_t LABEL_TABLE = STACK_BASE - MAX_LABELS * 16;  // top of heap
constexpr uint64_t MAX_STEPS = 100'000'000;

enum Op : uint32_t {
    HLT, MOV, ALU, AND, OR, XOR, SLL, SRL, LOAD, READ, PUSH, POP,
    CMP, JMP, JZ, JNZ, JL, JG, CALL, RET,
    JGE, JLE, JV, JDZ, NOT, SRA, INT, LDS, STS, MOD
};
enum Flag : uint16_t { FZ = 1, FN = 2, FC = 4, FV = 8, FDZ = 16 };

// [31 type][30:24 opcode][23:20 Rd][19:16 Rs1][15:12 Rs2][11:8 operator][7:0 imm8]
constexpr uint32_t enc(uint32_t op, uint32_t type = 0, uint32_t rd = 0, uint32_t low20 = 0) {
    return type << 31 | op << 24 | rd << 20 | (low20 & 0xFFFFF);
}

struct Machine {
    std::vector<uint8_t> flash = std::vector<uint8_t>(FLASH_SIZE);
    std::vector<uint8_t> psram = std::vector<uint8_t>(PSRAM_SIZE);
    std::vector<uint8_t> sram = std::vector<uint8_t>(SRAM_SIZE);
    Q R[16];
    uint64_t SP = STACK_BASE, SB = STACK_BASE, PC = 0, LR = 0;
    uint16_t F = 0;
    uint32_t labelCount = 0;

    Q mem(uint64_t a) const { Q v; std::memcpy(&v, &sram[a], 16); return v; }
    void setMem(uint64_t a, Q v) { std::memcpy(&sram[a], &v, 16); }

    static uint64_t heapAddr(uint64_t word) {
        if (word >= LABEL_TABLE / 16) throw std::runtime_error("heap address out of range");
        return word * 16;
    }
    static uint64_t regAddr(Q r) {
        if (r.lo || r.neg()) throw std::runtime_error("address must be a non-negative integer");
        return heapAddr(r.hi);
    }
    void zn(Q v) { F = (v.zero() ? FZ : 0) | (v.neg() ? FN : 0); }

    Q addsub(Q a, Q b, bool sub) {
        Q r = sub ? qsub(a, b) : qadd(a, b);
        zn(r);
        if (sub ? !uge(a, b) : !uge(r, a)) F |= FC;
        bool sameSign = sub ? a.neg() != b.neg() : a.neg() == b.neg();
        if (sameSign && r.neg() != a.neg()) F |= FV;
        return r;
    }

    // slot 0 = top of stack (last pushed)
    uint64_t slot(uint32_t n) const {
        if ((uint64_t)n >= (SP - SB) / 16) throw std::runtime_error("stack offset out of range");
        return SP - 16 * ((uint64_t)n + 1);
    }

    uint32_t fetch() const {
        bool inFlash = PC >= FLASH_BASE;
        uint64_t off = inFlash ? PC - FLASH_BASE : PC;
        const auto& m = inFlash ? flash : psram;
        if (off + 4 > m.size()) throw std::runtime_error("PC out of range");
        uint32_t w;
        std::memcpy(&w, &m[off], 4);
        return w;
    }

    bool step() {
        uint32_t w = fetch();
        uint32_t type = w >> 31, op = (w >> 24) & 0x7F, rd = (w >> 20) & 15;
        uint32_t rs1 = (w >> 16) & 15, rs2 = (w >> 12) & 15, fn = (w >> 8) & 15, imm20 = w & 0xFFFFF;
        uint64_t next = PC + 4;
        Q a = R[rs1], b = R[rs2];

        auto jump = [&](bool cond) {
            if (!cond) return;
            uint64_t n = imm20;
            if (!type) {  // label number is in a register
                if (a.lo || a.hi >= labelCount) throw std::runtime_error("bad label number in register");
                n = a.hi;
            }
            next = mem(LABEL_TABLE + (n % MAX_LABELS) * 16).hi;
            };
        bool less = !!(F & FN) != !!(F & FV);

        switch (op) {
        case HLT: return false;
        case MOV:  // type 1: signed 20-bit integer constant
            if (type) R[rd] = { 0, (uint64_t)(int64_t)((int32_t)(imm20 << 12) >> 12) };
            else R[rd] = a;
            break;
        case ALU:
            if (fn < 2) R[rd] = addsub(a, b, fn == 1);
            else if (fn == 3 && b.zero()) F = FDZ;  // Rd unchanged
            else {
                bool ovf = false;
                Q r = fn == 2 ? qmul(a, b, ovf) : qdiv(a, b, ovf);
                zn(r);
                if (ovf) F |= FV;
                R[rd] = r;
            }
            break;
        case AND: R[rd] = { a.lo & b.lo, a.hi & b.hi }; zn(R[rd]); break;
        case OR:  R[rd] = { a.lo | b.lo, a.hi | b.hi }; zn(R[rd]); break;
        case XOR: R[rd] = { a.lo ^ b.lo, a.hi ^ b.hi }; zn(R[rd]); break;
        case SLL: R[rd] = qshl(a, b.hi); zn(R[rd]); break;  // shift = integer part
        case SRL: R[rd] = qshr(a, b.hi); zn(R[rd]); break;
        case LOAD:  // type 0: [Rd] = Rs1;  type 1: [imm20] = Rd
            if (type) setMem(heapAddr(imm20), R[rd]);
            else setMem(regAddr(R[rd]), a);
            break;
        case READ: R[rd] = mem(type ? heapAddr(imm20) : regAddr(a)); break;
        case PUSH:  // type 1: push Link
            if (SP + 16 > SRAM_SIZE) throw std::runtime_error("stack overflow");
            setMem(SP, type ? Q{ 0, LR } : R[rd]);
            SP += 16;
            break;
        case POP:
            if (SP < SB + 16) throw std::runtime_error("stack underflow");
            SP -= 16;
            if (type) LR = mem(SP).hi; else R[rd] = mem(SP);
            break;
        case CMP: addsub(a, b, true); break;
        case JMP: jump(true); break;
        case JZ:  jump(F & FZ); break;
        case JNZ: jump(!(F & FZ)); break;
        case JL:  jump(less); break;
        case JG:  jump(!(F & FZ) && !less); break;
        case CALL: LR = next; jump(true); break;
        case RET: next = LR; break;
        case JGE: jump(!less); break;
        case JLE: jump((F & FZ) || less); break;
        case JV:  jump(F & FV); break;
        case JDZ: jump(F & FDZ); break;
        case MOD:
            if (b.zero()) F = FDZ;  // Rd unchanged
            else { R[rd] = qmod(a, b); zn(R[rd]); }
            break;
        case NOT: R[rd] = { ~a.lo, ~a.hi }; zn(R[rd]); break;
        case SRA: R[rd] = a.neg() ? qnot(qshr(qnot(a), b.hi)) : qshr(a, b.hi); zn(R[rd]); break;
        case INT: R[rd] = { 0, a.hi }; zn(R[rd]); break;  // floor
        case LDS: R[rd] = mem(slot(imm20)); break;
        case STS: setMem(slot(imm20), R[rd]); break;
        default: throw std::runtime_error("unknown opcode");
        }
        PC = next;
        return true;
    }

    void dump() const {
        for (int i = 0; i < 16; i++)
            std::printf("R%-2d = %-42s [%016llx.%016llx]\n", i, qstr(R[i]).c_str(),
                (unsigned long long)R[i].hi, (unsigned long long)R[i].lo);
        std::printf("PC=%llx SP=%llx SB=%llx LR=%llx\n", (unsigned long long)PC,
            (unsigned long long)SP, (unsigned long long)SB, (unsigned long long)LR);
        std::printf("Flags: Z=%d N=%d C=%d V=%d DZ=%d\n", !!(F & FZ), !!(F & FN),
            !!(F & FC), !!(F & FV), !!(F & FDZ));
    }
};

struct Line { std::string file; int num; bool inFlash; std::vector<std::string> tok; };

struct Assembler {
    Machine& m;
    std::map<std::string, uint32_t> labels, symbols;
    std::vector<Line> code;
    uint64_t heapWords = 0, flashPos = 0, psramPos = 0;

    static std::string upper(std::string s) {
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s;
    }
    static std::runtime_error at(const std::string& f, int n, const std::string& what) {
        return std::runtime_error(f + ":" + std::to_string(n) + ": " + what);
    }

    // first pass: labels, data, instruction positions
    void scan(const std::string& file, bool inFlash) {
        std::ifstream in(file);
        if (!in) throw std::runtime_error("cannot open " + file);
        std::string text, section = ".text";
        for (int num = 1; std::getline(in, text); num++) try {
            if (num == 1 && text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
            text = text.substr(0, text.find(';'));
            std::replace(text.begin(), text.end(), ',', ' ');
            std::istringstream ss(text);
            std::vector<std::string> t;
            for (std::string s; ss >> s;) t.push_back(s);
            if (!t.empty() && t[0].back() == ':') {
                uint64_t index = labels.size();
                std::string name = t[0].substr(0, t[0].size() - 1);
                if (index >= MAX_LABELS) throw std::runtime_error("too many labels");
                if (!labels.emplace(name, (uint32_t)index).second) throw std::runtime_error("duplicate label " + name);
                uint64_t target = inFlash ? FLASH_BASE + flashPos : psramPos;
                m.setMem(LABEL_TABLE + index * 16, { 0, target });
                m.labelCount = (uint32_t)index + 1;
                t.erase(t.begin());
            }
            if (t.empty()) continue;
            std::string head = upper(t[0]);
            if (head == ".TEXT" || head == ".DATA" || head == ".BSS") section = t[0];
            else if (head == ".STORE" || head == ".SPACE") {
                if (t.size() != 3) throw std::runtime_error(head + " needs NAME and value");
                if (!symbols.emplace(t[1], (uint32_t)heapWords).second) throw std::runtime_error("duplicate name " + t[1]);
                uint64_t count = 1;
                if (head == ".STORE") m.setMem(Machine::heapAddr(heapWords), qparse(t[2]));
                else count = qparse(t[2]).hi;
                if (count > LABEL_TABLE / 16 - heapWords) throw std::runtime_error("heap is full");
                heapWords += count;
            }
            else {
                if (upper(section) != ".TEXT") throw std::runtime_error("instruction outside .text");
                uint64_t& pos = inFlash ? flashPos : psramPos;
                if (pos + 4 > (inFlash ? FLASH_SIZE : PSRAM_SIZE)) throw std::runtime_error("code is too big");
                pos += 4;
                code.push_back({ file, num, inFlash, t });
            }
        }
        catch (const std::exception& e) { throw at(file, num, e.what()); }
    }

    static uint32_t reg(const std::string& s) {
        std::string u = upper(s);
        for (int i = 0; i < 16; i++)
            if (u == "R" + std::to_string(i)) return i;
        throw std::runtime_error("bad register " + s);
    }
    static bool isReg(const std::string& s) {
        return s.size() > 1 && (s[0] == 'R' || s[0] == 'r') && std::isdigit((unsigned char)s[1]);
    }
    uint32_t address(const std::string& s) const {
        auto it = symbols.find(s);
        if (it != symbols.end()) return it->second;
        Q v = qparse(s);
        if (v.lo || v.neg() || v.hi > 0xFFFFF) throw std::runtime_error("bad imm20 " + s);
        return (uint32_t)v.hi;
    }

    uint32_t encode(std::vector<std::string> t) const {
        std::string op = upper(t[0]);
        auto need = [&](size_t n) {
            if (t.size() != n + 1) throw std::runtime_error("wrong operand count for " + op);
            };
        auto regs3 = [&](Op code_, uint32_t fn) {
            return enc(code_, 0, reg(t[1]), reg(t[2]) << 16 | reg(t[3]) << 12 | fn << 8);
            };
        static const std::map<std::string, uint32_t> alu{ { "+", 0 },{ "-", 1 },{ "*", 2 },{ "/", 3 } };
        static const std::map<std::string, Op> three{ { "AND", AND },{ "OR", OR },{ "XOR", XOR },{ "SLL", SLL },{ "SRL", SRL },{ "SRA", SRA },{ "MOD", MOD } };
        static const std::map<std::string, Op> jumps{ { "JMP", JMP },{ "JZ", JZ },{ "JNZ", JNZ },{ "JL", JL },{ "JG", JG },{ "CALL", CALL },
            { "JGE", JGE },{ "JLE", JLE },{ "JV", JV },{ "JDZ", JDZ } };

        if (op == "HLT" || op == "RET") { need(0); return enc(op == "HLT" ? HLT : RET); }
        if (op == "ALU") {
            need(4);
            auto it = alu.find(t[4]);
            if (it == alu.end()) throw std::runtime_error("bad ALU operator " + t[4]);
            return regs3(ALU, it->second);
        }
        if (three.count(op)) { need(3); return regs3(three.at(op), 0); }
        if (jumps.count(op)) {
            need(1);
            if ((op == "JMP" || op == "CALL") && isReg(t[1])) return enc(jumps.at(op), 0, 0, reg(t[1]) << 16);
            auto it = labels.find(t[1]);
            if (it == labels.end()) throw std::runtime_error("unknown label " + t[1]);
            return enc(jumps.at(op), 1, 0, it->second);
        }
        if (op == "MOVI") {
            need(2);
            // a name gives the variable's heap address or the label's number
            auto var = symbols.find(t[2]);
            auto lab = labels.find(t[2]);
            if (var != symbols.end() && lab != labels.end()) throw std::runtime_error("ambiguous name " + t[2]);
            if (var != symbols.end()) return enc(MOV, 1, reg(t[1]), var->second);
            if (lab != labels.end()) return enc(MOV, 1, reg(t[1]), lab->second);
            Q v = qparse(t[2]);
            int64_t i = (int64_t)v.hi;
            if (v.lo || i < -524288 || i > 524287) throw std::runtime_error("MOVI needs an integer -524288..524287");
            return enc(MOV, 1, reg(t[1]), (uint32_t)v.hi);
        }
        if (op == "NOT" || op == "INT") { need(2); return enc(op == "NOT" ? NOT : INT, 0, reg(t[1]), reg(t[2]) << 16); }
        if (op == "LDS") { need(2); return enc(LDS, 1, reg(t[1]), address(t[2])); }
        if (op == "STS") { need(2); return enc(STS, 1, reg(t[2]), address(t[1])); }
        if (op == "MOV") { need(2); return enc(MOV, 0, reg(t[1]), reg(t[2]) << 16); }
        if (op == "CMP") { need(2); return enc(CMP, 0, 0, reg(t[1]) << 16 | reg(t[2]) << 12); }
        if (op == "LOAD") {
            need(2);
            if (isReg(t[1])) return enc(LOAD, 0, reg(t[1]), reg(t[2]) << 16);
            return enc(LOAD, 1, reg(t[2]), address(t[1]));
        }
        if (op == "READ") {
            need(2);
            if (isReg(t[2])) return enc(READ, 0, reg(t[1]), reg(t[2]) << 16);
            return enc(READ, 1, reg(t[1]), address(t[2]));
        }
        if (op == "PUSH" || op == "POP") {
            need(1);
            Op c = op == "PUSH" ? PUSH : POP;
            if (upper(t[1]) == "LR") return enc(c, 1);
            return enc(c, 0, reg(t[1]));
        }
        throw std::runtime_error("unknown instruction " + t[0]);
    }

    // second pass: machine code
    void emit() {
        uint64_t f = 0, p = 0;
        for (const auto& l : code) try {
            uint32_t w = encode(l.tok);
            uint64_t& pos = l.inFlash ? f : p;
            std::memcpy(&(l.inFlash ? m.flash : m.psram)[pos], &w, 4);
            pos += 4;
        }
        catch (const std::exception& e) { throw at(l.file, l.num, e.what()); }
    }
};

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: emu program.asm [lib.asm]"); return 1; }
    Machine m;
    try {
        Assembler as{ m };
        if (argc > 2) as.scan(argv[2], true);
        as.scan(argv[1], false);
        as.emit();
        // start at main, otherwise at the first instruction of the program
        auto it = as.labels.find("main");
        if (it != as.labels.end()) m.PC = m.mem(LABEL_TABLE + (uint64_t)it->second * 16).hi;
        uint64_t steps = 0;
        while (m.step())
            if (++steps >= MAX_STEPS) throw std::runtime_error("step limit reached");
    }
    catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s (PC=%llx)\n", e.what(), (unsigned long long)m.PC);
        m.dump();
        return 1;
    }
    m.dump();
}