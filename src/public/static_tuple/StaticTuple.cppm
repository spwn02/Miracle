export module Miracle.StaticTuple;

import std;

import Miracle.Numeric;

export namespace Miracle {

struct DataMemberOptions final {
  bool no_unique_address{};
};

template <DataMemberOptions Options = {}, class... Ts>
struct StaticTuple final {
  struct Storage;

  consteval {
    usize index{};
    std::meta::define_aggregate(^^Storage,
        {
            std::meta::data_member_spec(^^Ts,
                {
                    .name = std::format("field{}", index++),
                    .no_unique_address = Options.no_unique_address})...});
  }

  static constexpr std::span<const std::meta::info> members = // NOLINT(readability-identifier-naming)
      std::define_static_array(
          std::meta::nonstatic_data_members_of(^^Storage, std::meta::access_context::current()));

  Storage storage;

  constexpr StaticTuple() noexcept((std::is_nothrow_default_constructible_v<Ts> and ...))
    requires(std::is_default_constructible_v<Ts> and ...)
  = default;
  constexpr explicit StaticTuple(Ts... values) noexcept((std::is_nothrow_move_constructible_v<Ts> and ...))
      : storage(std::move(values)...) {
  }
  constexpr ~StaticTuple() noexcept((std::is_nothrow_destructible_v<Ts> and ...)) = default;

  constexpr StaticTuple(const StaticTuple &) noexcept((std::is_nothrow_copy_constructible_v<Ts> and ...))
    requires(std::is_copy_constructible_v<Ts> and ...)
  = default;
  constexpr auto operator=(const StaticTuple &) noexcept(
      ((std::is_nothrow_copy_constructible_v<Ts> and std::is_nothrow_copy_assignable_v<Ts>) and ...))
      -> StaticTuple &
    requires((std::is_copy_constructible_v<Ts> and std::is_copy_assignable_v<Ts>) and ...)
  = default;
  constexpr StaticTuple(StaticTuple &&) noexcept((std::is_nothrow_move_constructible_v<Ts> and ...))
    requires(std::is_move_constructible_v<Ts> and ...)
  = default;
  constexpr auto operator=(StaticTuple &&) noexcept(
      ((std::is_nothrow_move_constructible_v<Ts> and std::is_nothrow_move_assignable_v<Ts>) and ...))
      -> StaticTuple &
    requires((std::is_move_constructible_v<Ts> and std::is_move_assignable_v<Ts>) and ...)
  = default;

  template <usize I>
  constexpr auto get() noexcept -> std::tuple_element_t<I, StaticTuple<Options, Ts...>> & {
    return storage.[:members[I]:];
  }

  template <usize I>
  constexpr auto get() const noexcept -> const std::tuple_element_t<I, StaticTuple<Options, Ts...>> & {
    return storage.[:members[I]:];
  }

  template <usize I>
  constexpr auto operator[]() noexcept -> std::tuple_element_t<I, StaticTuple<Options, Ts...>> & {
    return get<I>();
  }

  template <usize I>
  constexpr auto operator[]() const noexcept -> const std::tuple_element_t<I, StaticTuple<Options, Ts...>> & {
    return get<I>();
  }
};

} // namespace Miracle

using namespace Miracle;

template <usize I, DataMemberOptions Options, class... Ts>
struct std::tuple_element<I, StaticTuple<Options, Ts...>> {
  static constexpr std::array types = {^^Ts...};
  using type = [:types[I]:];
};
