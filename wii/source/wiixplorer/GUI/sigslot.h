/****************************************************************************
 * sigslot.h - Public domain signal/slot library by Sarah Thompson (2002).
 * Imported as a dependency of WiiXplorer's customized libwiigui.
 ****************************************************************************/
#ifndef SIGSLOT_H__
#define SIGSLOT_H__
#include <set>
#include <list>
#define _SIGSLOT_SINGLE_THREADED
#ifndef SIGSLOT_DEFAULT_MT_POLICY
#define SIGSLOT_DEFAULT_MT_POLICY single_threaded
#endif
namespace sigslot {
class single_threaded {
public:
    virtual ~single_threaded() {}
    virtual void lock() {}
    virtual void unlock() {}
};
template<class P> class has_slots;
template<class P> class lock_block {
    P *mutex;
public:
    explicit lock_block(P *p): mutex(p) { mutex->lock(); }
    ~lock_block() { mutex->unlock(); }
};
template<class P> class has_slots : public P {
    typedef std::set<class _signal_base<P>*> sender_set;
    sender_set senders;
public:
    void signal_connect(class _signal_base<P>* s) { senders.insert(s); }
    void signal_disconnect(class _signal_base<P>* s) { senders.erase(s); }
    virtual ~has_slots() {}
};
template<class P> class _signal_base : public P {
public:
    virtual void slot_disconnect(has_slots<P>*) = 0;
};
template<class P> class signal0 : public _signal_base<P> {
    struct connection { has_slots<P>* target; void (has_slots<P>::*method)(); };
};
}
#endif
