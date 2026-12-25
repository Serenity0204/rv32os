#pragma once
#include "PageReplacementPolicy.hpp"
#include "StubFileSystem.hpp"

using VFSImpl = StubFileSystem;
using PageReplacementPolicyImpl = ClockPolicy;