export module Miracle.Format:Render;

import std;
import Miracle.Numeric;

import :Types;
import :Style;
import :Emit;
import :Message;

namespace Miracle::format {

/// Adapts an output iterator to the `TextSink` protocol. Iterator writes cannot report failure.
template <class OutputIterator>
class IteratorSink final {
public:
  constexpr explicit IteratorSink(OutputIterator out)
      : out_(std::move(out)) {
  }

  constexpr auto write(const std::string_view text) -> bool {
    out_ = std::ranges::copy(text, std::move(out_)).out;
    return true;
  }

  [[nodiscard]] constexpr auto release() -> OutputIterator {
    return std::move(out_);
  }

private:
  OutputIterator out_;
};

} // namespace Miracle::format

export namespace Miracle::format {

/// Renders `message` into `out`. Plain presentation or `ColorMode::Never` writes exactly `message.view()`;
/// otherwise styled ranges are wrapped in SGR sequences, never leak into neighbours and end with a reset.
/// Not `noexcept`: the iterator may throw.
template <std::output_iterator<char> OutputIterator>
[[nodiscard]] auto renderTo(const Message &message, OutputIterator out, const RenderPolicy policy = {})
    -> OutputIterator {
  IteratorSink<OutputIterator> sink{std::move(out)};
  RenderState state{.policy = policy};
  AnsiWriter<IteratorSink<OutputIterator>> writer{sink, state};

  // Iterator writes cannot fail, so the results carry no information.
  const std::string_view text = message.view();
  usize position{};
  for (const auto &[begin, end, style] : message.styles()) {
    std::ignore = writer.put(text.substr(position, begin - position), Style{});
    std::ignore = writer.put(text.substr(begin, end - begin), style);
    position = end;
  }
  std::ignore = writer.put(text.substr(position), Style{});
  std::ignore = writer.finish();
  return sink.release();
}

/// Renders `message` into a new string. May allocate and is therefore not `noexcept`.
[[nodiscard]] auto render(const Message &message, const RenderPolicy policy = {}) -> std::string {
  std::string result;
  std::ignore = renderTo(message, std::back_inserter(result), policy);
  return result;
}

} // namespace Miracle::format
