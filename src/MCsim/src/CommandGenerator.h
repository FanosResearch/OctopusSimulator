#ifndef COMMANDGENERATOR_H
#define COMMANDGENERATOR_H

#include <queue>
#include <vector>
#include "Request.h"
#include "BusPacket.h"
#include "CommandQueue.h"

namespace MCsim
{
	class CommandGenerator
	{
	public:
		CommandGenerator(unsigned int dataBus);
		virtual ~CommandGenerator();
		virtual bool commandGenerate(Request *request, bool open) = 0;

		BusPacket *getCommand();
		void removeCommand();
		unsigned int bufferSize();

	protected:
		unsigned int dataBusSize;
		// One flag per MC bank index, true until that bank's first access (the device starts with every
		// bank idle, so the first access needs ACT but no PRE). Grown on use: with BankGroups=FLAT the
		// index runs to BG * banksPerGroup - 1 (16 banks). It was bool first[8]; banks 8-15 read and
		// wrote past its end (struct padding and lookupTable's header), so whether their first access
		// issued PRE+ACT or ACT depended on leftover heap contents.
		std::vector<bool> first;
		bool isFirstAccess(unsigned int bank)
		{
			if (bank >= first.size())
				first.resize(bank + 1, true);
			return first[bank];
		}
		std::map<unsigned int, std::pair<unsigned int, unsigned int>> lookupTable;
		std::queue<BusPacket *> commandBuffer;
	};
} // namespace MCsim

#endif /* COMMANDGENERATOR_H */
