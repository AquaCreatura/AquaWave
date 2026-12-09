#pragma once
#include <optional>
#include <utility>

namespace utility_aqua
{
	// aqua_opt<T> - optional value.
	//
	// Historically a hand-rolled wrapper over std::unique_ptr<T>. It is now a
	// thin façade over std::optional<T> (no dynamic allocation, value semantics,
	// correct copy/move) that deliberately preserves the original public API so
	// existing call sites compile unchanged:
	//   * value()   returns a default-constructed T when empty (does NOT throw,
	//               unlike std::optional::value());
	//   * emplace() and operator T* return a pointer (std::optional returns a
	//               reference / has no conversion to T*).
	// New code may prefer std::optional directly; this alias keeps migration
	// incremental and safe.
	template<typename W>
	struct aqua_opt
	{
		aqua_opt() = default;
		aqua_opt(const aqua_opt&) = default;
		aqua_opt(aqua_opt&&) noexcept = default;
		aqua_opt& operator=(const aqua_opt&) = default;
		aqua_opt& operator=(aqua_opt&&) noexcept = default;

		// Construct in place (no args -> default-construct); returns a pointer,
		// matching the old signature used as `opt.emplace()->field = x;`.
		W* emplace() { opt_.emplace(); return std::addressof(*opt_); }
		template<class... Args>
		W* emplace(Args&&... args) { opt_.emplace(std::forward<Args>(args)...); return std::addressof(*opt_); }

		// Never throws: yields a default value when empty.
		W value() const { return opt_ ? *opt_ : W(); }
		W value_or(const W& fallback) const { return opt_ ? *opt_ : fallback; }

		// Pointer-like access; yields nullptr when empty (old behaviour).
		operator W* () { return opt_ ? std::addressof(*opt_) : nullptr; }
		W* operator->() { return opt_ ? std::addressof(*opt_) : nullptr; }
		const W* operator->() const { return opt_ ? std::addressof(*opt_) : nullptr; }
		W& operator*() { return *opt_; }
		const W& operator*() const { return *opt_; }

		operator bool() const { return opt_.has_value(); }
		bool has_value() const { return opt_.has_value(); }

		// Assign a plain value (old signature returned the stored value).
		const W& operator=(const W& v) { opt_ = v; return *opt_; }

		void reset() { opt_.reset(); }

	private:
		std::optional<W> opt_;
	};
};
