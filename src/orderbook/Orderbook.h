#pragma once

#ifdef MAP_ORDERBOOK
#include "MapOrderbook.h"
using Orderbook = MapOrderbook;
#else
#include "VectorOrderbook.h"
using Orderbook = VectorOrderbook;
#endif
