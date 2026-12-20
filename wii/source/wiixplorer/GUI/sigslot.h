/****************************************************************************
 * Minimal single-threaded signal/slot implementation for WiiXplorer GUI.
 * API-compatible subset used by GuiElement, GuiFrame and GuiButton.
 ****************************************************************************/
#ifndef SIGSLOT_H__
#define SIGSLOT_H__
#include <vector>
#include <functional>
namespace sigslot {
class single_threaded {
public:
    virtual ~single_threaded() {}
    virtual void lock() {}
    virtual void unlock() {}
};
template<class P = single_threaded> class has_slots : public P {};
template<typename... Args, class P = single_threaded>
class signal {
    typedef std::function<void(Args...)> slot_type;
    std::vector<slot_type> slots;
public:
    signal() {}
    signal(const signal &) = delete;
    signal &operator=(const signal &) = delete;
    template<class Dest>
    void connect(Dest *dest, void (Dest::*method)(Args...)) {
        if (!dest || !method) return;
        slots.push_back([dest, method](Args... args) { (dest->*method)(args...); });
    }
    void emit(Args... args) {
        for (typename std::vector<slot_type>::iterator it = slots.begin(); it != slots.end(); ++it)
            (*it)(args...);
    }
    void operator()(Args... args) { emit(args...); }
    bool connected() const { return !slots.empty(); }
};
template<class A, class P = single_threaded> class signal1 : public signal<A, P> {};
template<class A, class B, class P = single_threaded> class signal2 : public signal<A, B, P> {};
template<class A, class B, class C, class P = single_threaded> class signal3 : public signal<A, B, C, P> {};
}
#endif
