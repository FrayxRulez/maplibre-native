#include <mln/storage/http_file_source.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/client_options.hpp>
#include <mln/util/run_loop.hpp>

namespace mln {

// Fails every request, for builds without an HTTP client; resources come from local files and the cache.
class HTTPFileSource::Impl {
public:
    Impl(const ResourceOptions& resourceOptions_, const ClientOptions& clientOptions_)
        : resourceOptions(resourceOptions_.clone()),
          clientOptions(clientOptions_.clone()) {}

    ResourceOptions resourceOptions;
    ClientOptions clientOptions;
};

HTTPFileSource::HTTPFileSource(const ResourceOptions& resourceOptions, const ClientOptions& clientOptions)
    : impl(std::make_unique<Impl>(resourceOptions, clientOptions)) {}

HTTPFileSource::~HTTPFileSource() = default;

std::unique_ptr<AsyncRequest> HTTPFileSource::request(const Resource&, Callback callback) {
    // Callers expect the response after request() returns, never from inside it.
    return util::RunLoop::Get()->invokeCancellable([callback = std::move(callback)] {
        Response response;
        response.error = std::make_unique<Response::Error>(Response::Error::Reason::Connection,
                                                           "HTTP is not available in this build");
        callback(response);
    });
}

void HTTPFileSource::setResourceOptions(ResourceOptions options) {
    impl->resourceOptions = options.clone();
}

ResourceOptions HTTPFileSource::getResourceOptions() {
    return impl->resourceOptions.clone();
}

void HTTPFileSource::setClientOptions(ClientOptions options) {
    impl->clientOptions = options.clone();
}

ClientOptions HTTPFileSource::getClientOptions() {
    return impl->clientOptions.clone();
}

} // namespace mln
