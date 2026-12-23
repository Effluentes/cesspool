#include <cstdlib>
#include <iostream>

#include <qpcpp.hpp>

void QP::QF_onClockTick(void) {}
void QP::QF::onStartup(void) {}
void QP::QF::onCleanup(void) {}

extern "C" void Q_onAssert(char_t const *const module, int_t const location)
{
    std::cerr << "QP assertion in " << module << ':' << location << '\n';
    std::abort();
}
