#pragma once
#include "Commands.hpp"

struct ModelListener {
    virtual void update(const Walk::View&, Walk::Notice) = 0;
    virtual void progress(const Walk::Progress&) = 0;
};
