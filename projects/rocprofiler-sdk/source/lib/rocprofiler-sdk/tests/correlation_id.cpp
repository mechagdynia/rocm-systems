// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "lib/rocprofiler-sdk/context/correlation_id.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <unordered_set>

namespace
{
namespace context = ::rocprofiler::context;

// Drops the reference construct() handed out, which retires an id nothing else holds.
void
retire(context::correlation_id* id)
{
    context::pop_latest_correlation_id(id);
    EXPECT_EQ(id->sub_ref_count(), 1U) << "the id had one reference left";
}
}  // namespace

TEST(correlation_id, retired_ids_are_reused)
{
    auto objects      = std::unordered_set<const context::correlation_id*>{};
    auto internal_ids = std::unordered_set<uint64_t>{};

    for(int i = 0; i < 1000; ++i)
    {
        auto* id = context::correlation_tracing_service::construct(1);
        ASSERT_NE(id, nullptr) << "iteration " << i;
        EXPECT_EQ(id->get_ref_count(), 1U) << "iteration " << i;
        EXPECT_EQ(id->get_kern_count(), 0U) << "iteration " << i;
        EXPECT_TRUE(internal_ids.emplace(id->internal).second)
            << "internal id " << id->internal << " was handed out twice";

        objects.emplace(id);
        retire(id);
    }

    EXPECT_EQ(objects.size(), 1U) << "each construct() should have reused the id retired before it";
}

TEST(correlation_id, live_ids_are_not_reused)
{
    auto* outer = context::correlation_tracing_service::construct(1);
    ASSERT_NE(outer, nullptr);
    auto* inner = context::correlation_tracing_service::construct(1);
    ASSERT_NE(inner, nullptr);

    EXPECT_NE(outer, inner) << "an id that still has a reference must not be handed out again";
    EXPECT_EQ(inner->ancestor, outer->internal);

    retire(inner);
    EXPECT_EQ(outer->get_ref_count(), 1U) << "retiring the inner id must not touch the outer one";
    retire(outer);
}

TEST(correlation_id, reused_id_starts_clean)
{
    auto* outer = context::correlation_tracing_service::construct(1);
    ASSERT_NE(outer, nullptr);
    auto* inner = context::correlation_tracing_service::construct(2);
    ASSERT_NE(inner, nullptr);
    ASSERT_NE(inner->ancestor, 0U);
    inner->add_kern_count();

    context::pop_latest_correlation_id(inner);
    EXPECT_EQ(inner->sub_ref_count(), 2U);
    EXPECT_EQ(inner->sub_ref_count(), 1U);
    retire(outer);

    // No id is on the thread's stack anymore, so the next one has no ancestor to inherit.
    auto* next = context::correlation_tracing_service::construct(1);
    ASSERT_NE(next, nullptr);
    EXPECT_EQ(next->ancestor, 0U) << "the ancestor of the previous use leaked into the reused id";
    EXPECT_EQ(next->get_kern_count(), 0U)
        << "the kernel count of the previous use leaked into the reused id";
    retire(next);
}