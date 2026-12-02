#pragma once
#include <cstdint>
#include <string>
#include <vector>

// AVM2 (ActionScript 3) bytecode patcher. The game's UI movies are Scaleform AS3; every movie carries its own copy of
// Quantic Dream's component library. At load time (game/as3bridge.cpp) the mod rewrites the ABC block so that chosen
// methods first call ExternalInterface.call("<callback>", this, <args>...), guarded by a try/catch that resumes the
// original code on any error. Nothing of the game is shipped: the patch is computed from the game's own bytes.
namespace dbha::abc {

struct Injection {
    std::string methodName;  // instance method (trait) name, any class, e.g. "onFocus"; "QDF_*" = prefix match,
                             // and then "<Class>.<method>" is passed as an extra string after `this`
    std::string callback;    // first argument of ExternalInterface.call, e.g. "DBHA_focus"
    int passArgs = 0;        // also pass the method's first N parameters (after `this`)
    std::string className;   // only this class (instance name, without package); empty = any class
    // Also pass these members of `this` (after the arguments), whatever their namespace (protected / private): each
    // is read with getproperty and the trait's own QName, found in the method's class or its superclasses (same ABC).
    // A method member arrives as a bound closure. A member that cannot be resolved leaves the method unpatched.
    std::vector<std::string> members;
    // Normally the first matching injection is the only one for a method; a chained one lets later matches add their
    // own call too (each call has its own guard).
    bool chain = false;
};

struct Result {
    bool ok = false;
    int patchedMethods = 0;
    std::string error;
};

// Returns the patched ABC in `out` (unchanged input -> ok with patchedMethods == 0).
Result Patch(const uint8_t* abc, size_t size, const std::vector<Injection>& inj, std::vector<uint8_t>& out);

}  // namespace dbha::abc
