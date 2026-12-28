#pragma once
#include "Commands.hpp"

struct ModelListener {
    virtual void update(const Walk::View&, Walk::Notice) = 0;
};
