// AVM2 bytecode patcher. Format reference: "ActionScript Virtual Machine 2 Overview" (Adobe), section 4.
// Only what is needed is parsed: the constant pool (to append strings/namespaces/multinames), method_info (param
// counts), traits of instances (to find methods by name), and method bodies (to prepend code). Everything else is
// copied byte for byte.
#include "game/abc.h"

#include <cstring>
#include <map>
#include <set>
#include <stdexcept>

namespace dbha::abc {
namespace {

struct Reader {
    const uint8_t* p;
    size_t n, i = 0;
    Reader(const uint8_t* d, size_t s) : p(d), n(s) {}
    void need(size_t k) const {
        if (i + k > n) throw std::runtime_error("truncated at " + std::to_string(i));
    }
    uint8_t u8() { need(1); return p[i++]; }
    uint16_t u16() { need(2); uint16_t v = p[i] | (p[i + 1] << 8); i += 2; return v; }
    uint32_t u30() {
        uint32_t v = 0;
        for (int s = 0; s < 35; s += 7) {
            uint8_t b = u8();
            v |= uint32_t(b & 0x7f) << s;
            if (!(b & 0x80)) break;
        }
        return v;
    }
    void skip(size_t k) { need(k); i += k; }
};

void W30(std::vector<uint8_t>& o, uint32_t v) {
    do {
        uint8_t b = v & 0x7f;
        v >>= 7;
        if (v) b |= 0x80;
        o.push_back(b);
    } while (v);
}
void Wbytes(std::vector<uint8_t>& o, const uint8_t* p, size_t k) { o.insert(o.end(), p, p + k); }

struct Multiname {
    uint8_t kind;
    uint32_t ns = 0, name = 0;
};

void SkipTraits(Reader& r, std::vector<std::pair<uint32_t, uint32_t>>* methods /* (name mn, method) */,
                std::vector<uint32_t>* names = nullptr /* every trait's name multiname */) {
    uint32_t count = r.u30();
    for (uint32_t t = 0; t < count; ++t) {
        uint32_t name = r.u30();
        uint8_t kind = r.u8();
        if (names) names->push_back(name);
        switch (kind & 0x0f) {
            case 0: case 6: {  // slot, const
                r.u30(); r.u30();
                uint32_t vindex = r.u30();
                if (vindex) r.u8();
                break;
            }
            case 1: case 2: case 3: {  // method, getter, setter
                r.u30();
                uint32_t m = r.u30();
                if (methods && (kind & 0x0f) == 1) methods->push_back({name, m});
                break;
            }
            case 4: case 5: r.u30(); r.u30(); break;  // class, function
            default: throw std::runtime_error("bad trait kind");
        }
        if (kind & 0x40) {  // ATTR_Metadata
            uint32_t mc = r.u30();
            for (uint32_t k = 0; k < mc; ++k) r.u30();
        }
    }
}

}  // namespace

Result Patch(const uint8_t* abc, size_t size, const std::vector<Injection>& inj, std::vector<uint8_t>& out) {
    Result res;
    try {
        Reader r(abc, size);
        r.u16(); r.u16();  // minor, major
        size_t poolStart = r.i;

        // ---- constant pool
        uint32_t nInt = r.u30();
        for (uint32_t k = 1; k < nInt; ++k) r.u30();
        uint32_t nUint = r.u30();
        for (uint32_t k = 1; k < nUint; ++k) r.u30();
        uint32_t nDbl = r.u30();
        if (nDbl > 1) r.skip(size_t(nDbl - 1) * 8);
        size_t numPoolsEnd = r.i;

        uint32_t nStr = r.u30();
        size_t strEntriesStart = r.i;
        std::vector<std::string> strings(nStr ? nStr : 1);
        for (uint32_t k = 1; k < nStr; ++k) {
            uint32_t len = r.u30();
            r.need(len);
            strings[k].assign(reinterpret_cast<const char*>(r.p + r.i), len);
            r.i += len;
        }
        size_t strEntriesEnd = r.i;

        uint32_t nNs = r.u30();
        size_t nsEntriesStart = r.i;
        std::vector<std::pair<uint8_t, uint32_t>> ns(nNs ? nNs : 1);
        for (uint32_t k = 1; k < nNs; ++k) {
            ns[k].first = r.u8();
            ns[k].second = r.u30();
        }
        size_t nsEntriesEnd = r.i;

        uint32_t nNsSet = r.u30();
        for (uint32_t k = 1; k < nNsSet; ++k) {
            uint32_t c = r.u30();
            for (uint32_t j = 0; j < c; ++j) r.u30();
        }
        size_t nsSetEnd = r.i;
        size_t nsSetStart = nsEntriesEnd;

        uint32_t nMn = r.u30();
        size_t mnEntriesStart = r.i;
        std::vector<Multiname> mn(nMn ? nMn : 1);
        for (uint32_t k = 1; k < nMn; ++k) {
            Multiname m{r.u8()};
            switch (m.kind) {
                case 0x07: case 0x0D: m.ns = r.u30(); m.name = r.u30(); break;
                case 0x0F: case 0x10: m.name = r.u30(); break;
                case 0x11: case 0x12: break;
                case 0x09: case 0x0E: m.name = r.u30(); r.u30(); break;
                case 0x1B: case 0x1C: r.u30(); break;
                case 0x1D: {
                    r.u30();
                    uint32_t c = r.u30();
                    for (uint32_t j = 0; j < c; ++j) r.u30();
                    break;
                }
                default: throw std::runtime_error("bad multiname kind " + std::to_string(m.kind));
            }
            mn[k] = m;
        }
        size_t mnEntriesEnd = r.i;

        // ---- method_info (param counts)
        size_t methodsStart = r.i;
        uint32_t nMethods = r.u30();
        std::vector<uint32_t> paramCount(nMethods);
        for (uint32_t k = 0; k < nMethods; ++k) {
            uint32_t pc = r.u30();
            paramCount[k] = pc;
            r.u30();
            for (uint32_t j = 0; j < pc; ++j) r.u30();
            r.u30();
            uint8_t flags = r.u8();
            if (flags & 0x08) {
                uint32_t oc = r.u30();
                for (uint32_t j = 0; j < oc; ++j) { r.u30(); r.u8(); }
            }
            if (flags & 0x80)
                for (uint32_t j = 0; j < pc; ++j) r.u30();
        }
        uint32_t nMeta = r.u30();
        for (uint32_t k = 0; k < nMeta; ++k) {
            r.u30();
            uint32_t c = r.u30();
            for (uint32_t j = 0; j < c; ++j) { r.u30(); r.u30(); }
        }
        uint32_t nClass = r.u30();
        std::vector<std::pair<uint32_t, uint32_t>> instMethods;
        std::map<uint32_t, uint32_t> methodClass;  // method -> instance name multiname
        std::map<uint32_t, uint32_t> methodInst;   // method -> instance index
        struct Inst { uint32_t name, super; std::vector<uint32_t> traits; };
        std::vector<Inst> insts(nClass);
        for (uint32_t k = 0; k < nClass; ++k) {
            uint32_t instName = r.u30();
            insts[k].name = instName;
            insts[k].super = r.u30();
            uint8_t flags = r.u8();
            if (flags & 0x08) r.u30();
            uint32_t ic = r.u30();
            for (uint32_t j = 0; j < ic; ++j) r.u30();
            r.u30();  // iinit
            size_t before = instMethods.size();
            SkipTraits(r, &instMethods, &insts[k].traits);
            for (size_t j = before; j < instMethods.size(); ++j) {
                methodClass[instMethods[j].second] = instName;
                methodInst[instMethods[j].second] = k;
            }
        }
        for (uint32_t k = 0; k < nClass; ++k) { r.u30(); SkipTraits(r, nullptr); }
        uint32_t nScript = r.u30();
        for (uint32_t k = 0; k < nScript; ++k) { r.u30(); SkipTraits(r, nullptr); }
        size_t bodiesStart = r.i;

        // ---- which methods to patch
        std::map<uint32_t, std::vector<const Injection*>> targets;
        auto mnName = [&](uint32_t m) -> const std::string* {
            if (m == 0 || m >= mn.size() || mn[m].name >= strings.size()) return nullptr;
            return &strings[mn[m].name];
        };
        // A member of `this` for a method: the trait's own name multiname in its class or a superclass (by name).
        auto findMember = [&](uint32_t method, const std::string& member) -> uint32_t {
            auto it = methodInst.find(method);
            if (it == methodInst.end()) return 0;
            uint32_t k = it->second;
            for (int guard = 0; guard < 64; ++guard) {
                for (uint32_t t : insts[k].traits) {
                    const std::string* n = mnName(t);
                    if (n && *n == member && (mn[t].kind == 0x07 || mn[t].kind == 0x0D)) return t;
                }
                const std::string* sup = mnName(insts[k].super);
                if (!sup) return 0;
                uint32_t next = UINT32_MAX;
                for (uint32_t j = 0; j < nClass; ++j) {
                    const std::string* n = mnName(insts[j].name);
                    if (n && *n == *sup) { next = j; break; }
                }
                if (next == UINT32_MAX) return 0;
                k = next;
            }
            return 0;
        };
        std::map<std::pair<uint32_t, const Injection*>, std::vector<uint32_t>> memberMn;
        for (auto& [nameMn, method] : instMethods) {
            if (nameMn >= mn.size() || method >= nMethods) continue;
            const Multiname& m = mn[nameMn];
            if (m.kind != 0x07 && m.kind != 0x0D) continue;
            if (m.name >= strings.size()) continue;
            for (auto& in : inj) {
                const std::string& nm = strings[m.name];
                bool prefix = !in.methodName.empty() && in.methodName.back() == '*';
                if (prefix ? nm.compare(0, in.methodName.size() - 1, in.methodName, 0, in.methodName.size() - 1) != 0
                           : nm != in.methodName)
                    continue;
                auto& list = targets[method];
                if (!list.empty() && !list.back()->chain) continue;  // first matching injection wins
                if (!in.className.empty()) {
                    uint32_t cmn = methodClass.count(method) ? methodClass[method] : 0;
                    if (cmn >= mn.size() || mn[cmn].name >= strings.size() || strings[mn[cmn].name] != in.className)
                        continue;
                }
                std::vector<uint32_t> mems;
                bool ok = true;
                for (auto& m : in.members) {
                    uint32_t t = findMember(method, m);
                    if (!t) { ok = false; break; }
                    mems.push_back(t);
                }
                if (!ok) continue;
                memberMn[{method, &in}] = std::move(mems);
                list.push_back(&in);
            }
        }
        for (auto it = targets.begin(); it != targets.end();) it = it->second.empty() ? targets.erase(it) : ++it;
        if (targets.empty()) {
            out.assign(abc, abc + size);
            res.ok = true;
            return res;
        }

        // ---- append what the injected code needs to the pools
        std::vector<std::string> newStrings;
        auto str = [&](const std::string& s) -> uint32_t {
            for (uint32_t k = 1; k < strings.size(); ++k)
                if (strings[k] == s) return k;
            strings.push_back(s);
            newStrings.push_back(s);
            return uint32_t(strings.size() - 1);
        };
        std::vector<std::pair<uint8_t, uint32_t>> newNs;
        auto pkgNs = [&](const std::string& name) -> uint32_t {
            uint32_t s = str(name);
            for (uint32_t k = 1; k < ns.size(); ++k)
                if (ns[k].first == 0x16 && ns[k].second == s) return k;
            ns.push_back({0x16, s});
            newNs.push_back({0x16, s});
            return uint32_t(ns.size() - 1);
        };
        std::vector<Multiname> newMn;
        auto qname = [&](uint32_t nsIdx, const std::string& name) -> uint32_t {
            uint32_t s = str(name);
            for (uint32_t k = 1; k < mn.size(); ++k)
                if (mn[k].kind == 0x07 && mn[k].ns == nsIdx && mn[k].name == s) return k;
            mn.push_back({0x07, nsIdx, s});
            newMn.push_back({0x07, nsIdx, s});
            return uint32_t(mn.size() - 1);
        };
        uint32_t mnEI = qname(pkgNs("flash.external"), "ExternalInterface");
        uint32_t mnCall = qname(pkgNs(""), "call");
        std::map<const Injection*, uint32_t> cbString;
        for (auto& in : inj) cbString[&in] = str(in.callback);
        std::map<uint32_t, uint32_t> tagString;  // prefix injections: method -> "<Class>.<method>"
        {
            std::map<uint32_t, uint32_t> methodName;
            for (auto& [nameMn, method] : instMethods) methodName[method] = nameMn;
            for (auto& [method, ins] : targets) {
                bool prefix = false;
                for (auto* in : ins) prefix |= !in->methodName.empty() && in->methodName.back() == '*';
                if (!prefix) continue;
                std::string cls = "?";
                auto c = methodClass.find(method);
                if (c != methodClass.end() && c->second < mn.size() && mn[c->second].name < strings.size())
                    cls = strings[mn[c->second].name];
                std::string fn = strings[mn[methodName[method]].name];
                tagString[method] = str(cls + "." + fn);
            }
        }

        // ---- emit
        out.clear();
        out.reserve(size + 4096 + targets.size() * 32);
        Wbytes(out, abc, poolStart);
        Wbytes(out, abc + poolStart, numPoolsEnd - poolStart);
        W30(out, uint32_t(strings.size()));
        Wbytes(out, abc + strEntriesStart, strEntriesEnd - strEntriesStart);
        for (auto& s : newStrings) {
            W30(out, uint32_t(s.size()));
            Wbytes(out, reinterpret_cast<const uint8_t*>(s.data()), s.size());
        }
        W30(out, uint32_t(ns.size()));
        Wbytes(out, abc + nsEntriesStart, nsEntriesEnd - nsEntriesStart);
        for (auto& n : newNs) {
            out.push_back(n.first);
            W30(out, n.second);
        }
        Wbytes(out, abc + nsSetStart, nsSetEnd - nsSetStart);
        W30(out, uint32_t(mn.size()));
        Wbytes(out, abc + mnEntriesStart, mnEntriesEnd - mnEntriesStart);
        for (auto& m : newMn) {
            out.push_back(m.kind);
            W30(out, m.ns);
            W30(out, m.name);
        }
        Wbytes(out, abc + methodsStart, bodiesStart - methodsStart);

        uint32_t nBodies = r.u30();
        W30(out, nBodies);
        for (uint32_t b = 0; b < nBodies; ++b) {
            size_t bodyStart = r.i;
            uint32_t method = r.u30();
            uint32_t maxStack = r.u30();
            uint32_t localCount = r.u30();
            uint32_t initScope = r.u30();
            uint32_t maxScope = r.u30();
            uint32_t codeLen = r.u30();
            r.need(codeLen);
            const uint8_t* code = r.p + r.i;
            r.i += codeLen;
            uint32_t nExc = r.u30();
            struct Exc { uint32_t from, to, target, type, var; };
            std::vector<Exc> exc(nExc);
            for (auto& e : exc) e = {r.u30(), r.u30(), r.u30(), r.u30(), r.u30()};
            size_t traitsStart = r.i;
            SkipTraits(r, nullptr);
            size_t bodyEnd = r.i;

            auto t = targets.find(method);
            if (t == targets.end()) {
                Wbytes(out, abc + bodyStart, bodyEnd - bodyStart);
                continue;
            }
            std::vector<uint8_t> pro;
            struct Guard { uint32_t from, to, target; };
            std::vector<Guard> guards;
            uint32_t needStack = 0;
            for (const Injection* inp : t->second) {
                const Injection& in = *inp;
                uint32_t extra = uint32_t(in.passArgs) < paramCount[method] ? uint32_t(in.passArgs) : paramCount[method];
                const auto& mems = memberMn[{method, inp}];
                bool isPrefix = !in.methodName.empty() && in.methodName.back() == '*';
                uint32_t tag = isPrefix && tagString.count(method) ? 1 : 0;
                uint32_t from = uint32_t(pro.size());
                pro.push_back(0x60); W30(pro, mnEI);                 // getlex ExternalInterface
                pro.push_back(0x2c); W30(pro, cbString[&in]);        // pushstring callback
                pro.push_back(0xd0);                                 // getlocal0 (this)
                if (tag) { pro.push_back(0x2c); W30(pro, tagString[method]); }  // pushstring "<Class>.<method>"
                for (uint32_t a = 1; a <= extra; ++a) {              // getlocal a
                    if (a <= 3) pro.push_back(uint8_t(0xd0 + a));
                    else { pro.push_back(0x62); W30(pro, a); }
                }
                for (uint32_t m : mems) {                            // getlocal0; getproperty <trait QName>
                    pro.push_back(0xd0);
                    pro.push_back(0x66); W30(pro, m);
                }
                uint32_t argc = 2 + tag + extra + uint32_t(mems.size());
                pro.push_back(0x4f); W30(pro, mnCall); W30(pro, argc);  // callpropvoid call, n
                uint32_t jumpAt = uint32_t(pro.size());
                pro.push_back(0x10); pro.push_back(1); pro.push_back(0); pro.push_back(0);  // jump +1 (over pop)
                uint32_t popAt = uint32_t(pro.size());
                pro.push_back(0x29);                                 // pop (exception handler: drop the error)
                guards.push_back({from, jumpAt, popAt});
                if (argc + 2 > needStack) needStack = argc + 2;
            }
            uint32_t shift = uint32_t(pro.size());

            W30(out, method);
            W30(out, maxStack < needStack ? needStack : maxStack);
            W30(out, localCount);
            W30(out, initScope);
            W30(out, maxScope);
            W30(out, codeLen + shift);
            Wbytes(out, pro.data(), pro.size());
            Wbytes(out, code, codeLen);
            W30(out, nExc + uint32_t(guards.size()));
            for (auto& g : guards) {  // our guards first
                W30(out, g.from); W30(out, g.to); W30(out, g.target); W30(out, 0); W30(out, 0);
            }
            for (auto& e : exc) {
                W30(out, e.from + shift); W30(out, e.to + shift); W30(out, e.target + shift);
                W30(out, e.type); W30(out, e.var);
            }
            Wbytes(out, abc + traitsStart, bodyEnd - traitsStart);
            ++res.patchedMethods;
        }
        if (r.i != size) Wbytes(out, abc + r.i, size - r.i);  // trailing bytes, if any
        res.ok = true;
    } catch (const std::exception& e) {
        res.ok = false;
        res.error = e.what();
    }
    return res;
}

}  // namespace dbha::abc
