#include "envoy/http/header_map.h"
#include "envoy/registry/registry.h"

#include "source/common/buffer/buffer_impl.h"
#include "source/extensions/filters/http/cache/cache_entry_utils.h"
#include "source/extensions/filters/http/cache/cache_headers_utils.h"
#include "source/extensions/http/cache/simple_http_cache/simple_http_cache.h"

#include "test/extensions/filters/http/cache/http_cache_implementation_test_common.h"
#include "test/mocks/server/factory_context.h"
#include "test/test_common/utility.h"

#include "gtest/gtest.h"

namespace Envoy {
namespace Extensions {
namespace HttpFilters {
namespace Cache {
namespace {

class SimpleHttpCacheTestDelegate : public HttpCacheTestDelegate {
public:
  std::shared_ptr<HttpCache> cache() override { return cache_; }
  bool validationEnabled() const override { return true; }

private:
  std::shared_ptr<SimpleHttpCache> cache_ = std::make_shared<SimpleHttpCache>();
};

INSTANTIATE_TEST_SUITE_P(SimpleHttpCacheTest, HttpCacheImplementationTest,
                         testing::Values(std::make_unique<SimpleHttpCacheTestDelegate>),
                         [](const testing::TestParamInfo<HttpCacheImplementationTest::ParamType>&) {
                           return "SimpleHttpCache";
                         });

// Regression test for envoyproxy/envoy#40469.
// In production, UpstreamRequest::onHeaders releases its LookupContext
// (lookup_ = nullptr) right after makeInsertContext() and before
// CacheInsertQueue::insertHeaders(). SimpleInsertContext keeps a reference to
// the request headers owned by the LookupRequest inside that LookupContext, so
// inserting a response that carries an allowed Vary header reads freed memory.
// This test mirrors that production order.
TEST_P(HttpCacheImplementationTest, VaryInsertAfterLookupContextReleased) {
  request_headers_.setCopy(Http::LowerCaseString("accept"), "image/*");
  LookupContextPtr lookup_context = lookup("/vary-after-release");
  InsertContextPtr inserter =
      cache()->makeInsertContext(std::move(lookup_context), encoder_callbacks_);
  // Production order: the lookup context is destroyed before the insert.
  lookup_context.reset();
  ASSERT_NE(inserter, nullptr);
  Http::TestResponseHeaderMapImpl response_headers{
      {":status", "200"},
      {"date", formatter_.fromTime(time_system_.systemTime())},
      {"cache-control", "public,max-age=3600"},
      {"vary", "accept"}};
  const ResponseMetadata metadata{time_system_.systemTime()};
  bool inserted = false;
  inserter->insertHeaders(
      response_headers, metadata, [&inserted](bool result) { inserted = result; },
      /*end_stream=*/true);
  pumpDispatcher();
  EXPECT_TRUE(inserted);
  inserter->onDestroy();

  // The varied entry must be retrievable with the same request headers.
  LookupContextPtr hit = lookup("/vary-after-release");
  EXPECT_EQ(lookup_result_.cache_entry_status_, CacheEntryStatus::Ok);
}

TEST(Registration, GetFactory) {
  HttpCacheFactory* factory = Registry::FactoryRegistry<HttpCacheFactory>::getFactoryByType(
      "envoy.extensions.http.cache.simple_http_cache.v3.SimpleHttpCacheConfig");
  ASSERT_NE(factory, nullptr);
  envoy::extensions::filters::http::cache::v3::CacheConfig config;
  testing::NiceMock<Server::Configuration::MockFactoryContext> factory_context;
  std::ignore = config.mutable_typed_config()->PackFrom(*factory->createEmptyConfigProto());
  EXPECT_EQ(factory->getCache(config, factory_context.server_factory_context_)->cacheInfo().name_,
            "envoy.extensions.http.cache.simple");
}

} // namespace
} // namespace Cache
} // namespace HttpFilters
} // namespace Extensions
} // namespace Envoy
