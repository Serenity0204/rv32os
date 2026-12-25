#pragma once
#include "PageReplacementPolicy.hpp"
#include "SchedulingPolicy.hpp"
#include "StubFileSystem.hpp"

using VFSImpl = StubFileSystem;
using PageReplacementPolicyImpl = ClockPolicy;
using SchedulingPolicyImpl = FairPolicy;