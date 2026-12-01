export module Miracle.Validation:Selection;

import Miracle.Meta;

import :Types;

export namespace Miracle::meta {

struct Selection {
  ValidationStatus status;
  std::span<const Info> entities;

  [[nodiscard]] constexpr explicit operator bool() const noexcept {
    return status == ValidationStatus::Satisfied;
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
    return {.status = ValidationStatus::Satisfied, .entities = fields(ctx.current, ctx.access)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct MembersSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = members(ctx.current, ctx.access)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct FunctionsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = functions(ctx.current, ctx.access)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct BasesSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = bases(ctx.current, ctx.access)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct EnumeratorsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = enumerators(ctx.current)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct ParametersSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = parameters(ctx.current)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct TemplateArgumentsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = templateArguments(ctx.current)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

struct AnnotationsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {.status = ValidationStatus::Satisfied, .entities = annotations(ctx.current)};
  } catch (const std::meta::exception &) {
    return {.status = ValidationStatus::InvalidDomain, .entities = {}};
  }
};

inline constexpr FieldsSelector fields{};
inline constexpr MembersSelector members{};
inline constexpr FunctionsSelector functions{};
inline constexpr BasesSelector bases{};
inline constexpr EnumeratorsSelector enumerators{};
inline constexpr ParametersSelector parameters{};
inline constexpr TemplateArgumentsSelector templateParameters{};
inline constexpr AnnotationsSelector annotations{};

} // namespace Miracle::meta::rules
