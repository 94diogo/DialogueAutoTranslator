// dat_translator: long-running line server for Dialogue Auto Translator.
// Loads one Bergamot model, then reads one source line per request from stdin
// and writes one translated line per request to stdout. Newlines inside a
// text are escaped as \n (backslash + n) so each request/response stays on one line.
// Usage: dat_translator <model-config.yml>

#include <future>
#include <iostream>
#include <string>

#include "translator/parser.h"
#include "translator/response.h"
#include "translator/response_options.h"
#include "translator/service.h"

namespace {

std::string unescapeLine(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '\\' && i + 1 < in.size() && in[i + 1] == 'n') {
      out.push_back('\n');
      ++i;
    } else {
      out.push_back(in[i]);
    }
  }
  return out;
}

std::string escapeLine(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  for (char c : in) {
    if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      continue;
    } else {
      out.push_back(c);
    }
  }
  return out;
}

}  // namespace

int main(int argc, char *argv[]) {
  using namespace marian::bergamot;

  if (argc < 2) {
    std::cerr << "usage: dat_translator <model-config.yml>\n";
    return 2;
  }

  AsyncService::Config serviceConfig;
  serviceConfig.numWorkers = 1;
  serviceConfig.cacheSize = 0;
  AsyncService service(serviceConfig);

  auto options = parseOptionsFromFilePath(argv[1]);
  std::shared_ptr<TranslationModel> model = service.createCompatibleModel(options);

  // Tell the caller the model is ready; the DLL waits for this line before sending work.
  std::cout << "READY" << std::endl;

  ResponseOptions responseOptions;
  std::string line;
  while (std::getline(std::cin, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::string source = unescapeLine(line);

    std::promise<Response> promise;
    std::future<Response> future = promise.get_future();
    auto callback = [&promise](Response &&response) { promise.set_value(std::move(response)); };

    service.translate(model, std::move(source), callback, responseOptions);
    Response response = future.get();

    std::cout << escapeLine(response.target.text) << std::endl;
  }
  return 0;
}
