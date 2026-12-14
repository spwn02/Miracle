export module Miracle.Validation:Selection;

import :Types;
import :Rule;

export namespace Miracle::meta::rules {

struct FieldsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {fields(ctx.current(), ctx.access())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct MembersSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {members(ctx.current(), ctx.access())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct FunctionsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {functions(ctx.current(), ctx.access())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct BasesSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {bases(ctx.current(), ctx.access())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct EnumeratorsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {enumerators(ctx.current())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct ParametersSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {parameters(ctx.current())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct TemplateArgumentsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {templateArguments(ctx.current())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct AnnotationsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {annotations(ctx.current())};
  } catch (const meta::exception &) {
    return {};
  }
};

struct SubobjectsSelector final {
  [[nodiscard]] static consteval auto select(const ValidationContext &ctx) noexcept -> Selection try {
    return {subobjects(ctx.current(), ctx.access())};
  } catch (const meta::exception &) {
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
inline constexpr SubobjectsSelector subobjects{};

} // namespace Miracle::meta::rules
