#ifndef PipeInterface_DEFINE
#define PipeInterface_DEFINE
#pragma once
#include <ipps.h>

#include <memory>
#include <vector>

namespace pipes {

struct PipeHolder {
	using sptr = std::shared_ptr<PipeHolder>;
	std::vector<Ipp32fc> complex_float_data;
	std::vector<Ipp32f>  float_data;

	std::vector<Ipp32fc> buffer_32fc;
};


// Chain-of-responsibility stage.
//
// ProcessData() is the non-virtual driver: it runs the stage via DoProcess()
// and advances to the next stage only when the stage asks to continue. This
// centralises the "call next_" boilerplate that every stage used to repeat,
// while preserving the original semantics where an early return stopped the
// chain (DoProcess returns false) and normal completion continued it (true).
class PipeInterface
{
public:
	using sptr = std::shared_ptr<PipeInterface>;

	virtual ~PipeInterface() = default;

	void AddNextPipe(PipeInterface::sptr& next_pipe) { next_ = next_pipe; }

	void ProcessData(PipeHolder::sptr meta_data)
	{
		if (!meta_data) return;
		if (DoProcess(meta_data) && next_)
			next_->ProcessData(meta_data);
	}

protected:
	// true -> continue the chain; false -> stop here.
	virtual bool DoProcess(PipeHolder::sptr meta_data) = 0;

	PipeInterface::sptr next_;
};

struct SimplePipeLine {
	void AddNextPipe(PipeInterface::sptr new_pipe);
	void Process(std::vector<Ipp32fc>& passed_data);
	void Process(std::vector<Ipp32f>& passed_data);

	std::vector<PipeInterface::sptr> pipes;
	PipeHolder::sptr meta;
};

}
#endif // PipeInterface_DEFINE
