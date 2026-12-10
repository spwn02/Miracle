export module Miracle.Validation:Selection;

import :Types;

export namespace Miracle::meta {

struct Selection {
  std::optional<std::span<const Info>> entities;

  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return static_cast<bool>(entities);
  }
};

template <class C>
concept Selector = requires(const C &condition, const ValidationContext &ctx) {
  { condition.select(ctx) } -> std::same_as<Selection>;
};

} // namespace Miracle::meta

export namespace Miracle::meta::rules {

struct FieldsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {fields(ctx.current(), ctx.access())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct MembersSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {members(ctx.current(), ctx.access())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct FunctionsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {functions(ctx.current(), ctx.access())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct BasesSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {bases(ctx.current(), ctx.access())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct EnumeratorsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {enumerators(ctx.current())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct ParametersSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {parameters(ctx.current())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct TemplateArgumentsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {templateArguments(ctx.current())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

struct AnnotationsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {annotations(ctx.current())};
  } catch (const std::meta::exception &) {
    return {};
  }
};

inline constexpr FieldsSelector fields{};
inline constexpr MembersSelector members{};
inline constexpr FunctionsSelector functions{};
inline constexpr BasesSelector bases{};
inline constexpr EnumeratorsSelector enumerators{};
inline constexpr ParametersSelector parameters{};
inline constexpr TemplateArgumentsSelector templateArguments{};
inline constexpr AnnotationsSelector annotations{};

} // namespace Miracle::meta::rules
