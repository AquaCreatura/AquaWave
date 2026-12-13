#pragma once

#include "Scheme/SchemeDefs.h"

#include <functional>
#include <map>
#include <vector>

namespace aqua
{
	class ArkInterface;
}

namespace scheme
{
	// One node's contribution to a registration batch. A node (or a DLL) appends
	// these to a vector via its RegisterArk(); the host then installs them. It
	// carries only the instance-independent info plus a factory, so it never
	// exposes a third-party node's internals to the main project (prompt 2.3).
	// Defined at namespace scope (after ArkRegistry) so node headers can name
	// scheme::ArkRegistration in their RegisterArk() signature.
	struct ArkRegistration;

	// Central registry of placeable arks. Every ark type that can appear on a
	// scheme registers itself here with three things:
	//   1. a static description (ArkInfo: category, identifier, title, icon,
	//      port counts) that does not need a live instance;
	//   2. a factory that builds a live instance;
	//   3. how the scheme presents the node (dialog / window / none).
	// This is the extension seam for future DLL plugins: a plugin DLL will
	// simply call ArkRegistry::Register() from its entry point, and the
	// palette, the serializer and the ship builder pick it up automatically.
	class ArkRegistry
	{
	public:
		// Static description provider: produces the instance-independent info
		// (per-node StaticArkInfo()).
		using InfoFn = aqua::ArkInfo (*)();
		// Instance factory: main window pointer is passed for parents.
		using Builder = std::function<aqua::ArkSptr(QWidget*)>;

		struct Entry
		{
			InfoFn             info = nullptr;
			Builder            build;
			ShipPresentation   presentation = ShipPresentation::kNone;
		};

		static ArkRegistry& instance();

		// Idempotent: re-registering a type replaces the previous entry.
		void Register(aqua::ArkType type, Entry entry);

		// Install a whole batch produced by RegisterArk() calls. Appends/overwrites
		// per type; never clears unrelated entries, so several sources of nodes
		// (built-ins, then each DLL) can register independently.
		void RegisterAll(const std::vector<ArkRegistration>& registrations);

		const Entry* Find(aqua::ArkType type) const;

		// All registered types in enum order.
		std::vector<aqua::ArkType> Types() const;

	private:
		ArkRegistry();
		std::map<int, Entry> entries_;
	};

	// Full definition (needs ArkRegistry::Entry complete).
	struct ArkRegistration
	{
		aqua::ArkType      type{ aqua::kUnknown };
		ArkRegistry::Entry entry;
	};

	// Build a live ark and hand it back as the interface pointer the registry
	// stores, so each node's RegisterArk() stays a one-liner.
	template <typename T, typename... Args>
	aqua::ArkSptr MakeArk(Args&&... args)
	{
		return std::static_pointer_cast<aqua::ArkInterface>(
			std::make_shared<T>(std::forward<Args>(args)...));
	}

	// Register every built-in node. Each node's RegisterArk(std::vector&) appends
	// its own ArkRegistration(s) to one batch; this collects them and installs the
	// batch. A DLL plugin does exactly the same for its nodes from its entry point
	// (either by calling RegisterArk(regs) on its own classes, or Register()
	// directly), and the palette, serializer and ship builder pick them up
	// automatically - the main project never edits a hard-coded list.
	void RegisterBuiltinArks();
}
