
#include "MemoryDevice.h"
#include "MemoryController.h"

#include <cstdlib>

using namespace MCsim;

MemoryDevice::MemoryDevice(unsigned int ranks) :

												 ranks(ranks)
{
	clockCycle = 0;
	// Test only: start the device clock elsewhere, e.g. just below 2^32, to check long
	// runs without simulating them (test/banking/mcsim_wrap.sh).
	if (const char *start = std::getenv("OCTOPUS_MCSIM_DEVICE_START_CYCLE"))
		clockCycle = std::strtoull(start, NULL, 0);
	bankGroups = 1;
	banks = 1;
	subArrays = 1;
	rows = 0;
	columns = 0;
	dataBusWidth = 0;
	memoryController = NULL;
}

MemoryDevice::~MemoryDevice()
{
	commandTrace.close();
	dataCycles.clear();
	memoryArray.clear();
	// for(auto it=pendingReadData.begin(); it!=pendingReadData.end(); it++) {
	// 	delete (*it);
	// }
	pendingReadData.clear();
}

void MemoryDevice::connectMemoryController(MemoryController *memCtlr)
{
	memoryController = memCtlr;
}

unsigned int MemoryDevice::get_DataBus()
{
	return dataBusWidth * 8;
}
unsigned int MemoryDevice::get_Rank()
{
	return ranks;
}
unsigned int MemoryDevice::get_BankGroup()
{
	return bankGroups;
}
unsigned int MemoryDevice::get_Bank()
{
	return banks;
}
unsigned int MemoryDevice::get_SubArray()
{
	return subArrays;
}
unsigned long MemoryDevice::get_Row()
{
	return rows;
}
unsigned long MemoryDevice::get_Column()
{
	return columns;
}

void MemoryDevice::update()
{
	if (!pendingReadData.empty())
	{
		for (unsigned int index = 0; index < dataCycles.size(); index++)
		{
			if (dataCycles[index] > 0)
			{
				dataCycles[index]--;
			}
		}
		if (dataCycles.front() == 0)
		{
			dataCycles.erase(dataCycles.begin());
			// Fix (stable a31d38a): receiveData() keeps no pointer to the packet generateData()
			// allocated; free it (it leaked about 100 B per DRAM read)
			BusPacket *data = pendingReadData.front();
			memoryController->receiveData(data);
			delete data;
			pendingReadData.erase(pendingReadData.begin());
		}
	}
	if (!postBuffer.empty())
	{
		for (unsigned int index = 0; index < postBuffer.size(); index++)
		{
			if (postCounter[index] > 0)
			{
				postCounter[index]--;
			}
		}
		if (postCounter.front() == 0)
		{
			receiveFromBus(postBuffer.front());
			delete postBuffer.front();
			postCounter.erase(postCounter.begin());
			postBuffer.erase(postBuffer.begin());
		}
	}
	clockCycle++;
}

void MemoryDevice::generateData(BusPacket *cmd)
{
	if (cmd->busPacketType == DATA)
	{
		updateDataArray(cmd);
	}
	else
	{
		if (cmd->busPacketType == RD || cmd->busPacketType == RDA)
		{
			pendingReadData.push_back(new BusPacket(DATA, cmd->requestorID, cmd->address, 0, 0, 0, 0, 0, cmd->data, cmd->arriveTime));
			dataCycles.push_back(get_constraints("tRL") + get_constraints("tBus"));
		}
	}
}
void MemoryDevice::updateDataArray(BusPacket *store)
{
}
