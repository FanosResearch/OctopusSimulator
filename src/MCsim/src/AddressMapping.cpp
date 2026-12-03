#include "AddressMapping.h"
#include "global.h"

using namespace MCsim;
using namespace std;

AddressMapping::AddressMapping(const std::string &format, const unsigned int (&memTable)[6], bool xorBankHash, bool flatBankGroups) : bankXor(xorBankHash), flatBG(flatBankGroups)
{
	unsigned int memIndex = 0;
	for (unsigned index = 0; index < format.size(); index++)
	{
		memIndex = format[index] - '0';
		if (memIndex > memOrg::Column)
		{
			DEBUG("Wrong Operation")
			abort();
		}
		else
		{
			decodeIndex.push_back(std::make_pair(memIndex, log2(memTable[memIndex])));
		}
		if (decodeIndex[index].first == memOrg::Bank)
			bankBits = decodeIndex[index].second;
		if (decodeIndex[index].first == memOrg::BankGroup)
			bgBits = decodeIndex[index].second;
		if (decodeIndex[index].first == memOrg::Column)
			decodeIndex[index].second -= 3;
	}
}

void AddressMapping::addressMapping(Request *request)
{
		int TX_SIZE_BITS=6;
		long long int temp_address = request->address >> TX_SIZE_BITS;
	// Case 1: Interleaved controllers such as (AMC, RTMem, PMC), normal translation
	// Decode the address from trace according to the address mapping scheme
	unsigned tempA = temp_address;
	unsigned tempB = temp_address;
	unsigned tempAddr = 0;
	for (int index = decodeIndex.size() - 1; index >= 0; index--)
	{
		tempA = tempA >> decodeIndex[index].second;
		tempA = tempA << decodeIndex[index].second;
		tempAddr = tempA ^ tempB;
		tempB = tempA >> decodeIndex[index].second;
		tempA = tempB;
		switch (decodeIndex[index].first)
		{
		case memOrg::Rank:
			request->addressMap[Rank] = tempAddr;
			request->rank = tempAddr;
			break;
		case memOrg::BankGroup:
			//request->addressMap[BankGroup] = tempAddr;
			request->bankGroup = tempAddr;
			break;
		case memOrg::Bank:
			request->addressMap[Bank] = tempAddr;
			request->bank = tempAddr;
			break;
		case memOrg::SubArray:
			//request->addressMap[SubArray] = tempAddr;
			request->subArray = tempAddr;
			break;
		case memOrg::Row:
			//request->addressMap[Row] = tempAddr;
			request->row = tempAddr;
			break;
		case memOrg::Column:
			//request->addressMap[Column] = tempAddr;
			request->col = tempAddr;
			break;
		default:
			abort();
		}
	}

// CLASP revision: optional XOR (permutation-based) bank interleaving, bank ^= XOR-fold of the row bits
	// (Zhang et al., MICRO 2000). With mapping 012345 the bank bits lie above all row bits, so an LLC victim and the
	// fill that evicts it fall into the same bank; hashing sends rows of different tags to different banks.
	// With BankGroups=FLAT the MC indexes banks as BG * banksPerGroup + bank (all bank groups are used; the device
	// interface splits the index again), and the XOR fold covers the bank-group bits too.
	unsigned int hb = bankBits;
	if (flatBG && bgBits > 0)
	{
		request->bank = (request->bankGroup << bankBits) | request->bank;
		hb = bankBits + bgBits;
	}
	if (bankXor && hb > 0)
	{
		unsigned int r = request->row, f = 0, m = (1u << hb) - 1;
		while (r) { f ^= r & m; r >>= hb; }
		request->bank ^= f;
	}
	if (flatBG && bgBits > 0)
		request->bankGroup = request->bank >> bankBits;
	request->addressMap[Bank] = request->bank;

// Case 2: Single Rank Bank Privatized Controllers
#ifdef SINGLE_RANK_BANK_PRIVATIZATION
	request->rank = 0;
	request->bank = request->requestorID;
	cout << "SINGLE_RANK_BANK_PRIVATIZATION: req_ID: "<< request->requestorID << endl;
#endif

// Case 3: Multiple Rank Bank Privatized Controllers- Manual allocation (Required some code modification based on the needs)
#ifdef MULTI_RANK_BANK_PRIVATIZATION
	// It should be carefully modified according to the requirement of specific controllers
	// Request->rank = request->requestorID%4;
	// ROC rank assignment
	if (request->requestorID < 8)
	{
		request->rank = request->requestorID % 3;
		// request->rank = 0;
	}
	else
	{
		// Request->rank = 2+ request->requestorID%2;
		request->rank = 3; // + request->requestorID%2;
	}
	request->bank = request->requestorID;
#endif

// bank privatization for 2 cores system 
#ifdef CORE2_BANK_PRIVATIZATION
	request->bankGroup = 0;
	request->bank = (request->requestorID <<3) +lowestBitsValue(request->bank,3);
#endif

// bank privatization for 4 cores system 
#ifdef CORE4_BANK_PRIVATIZATION
	request->bankGroup = 0;
	request->bank = (request->requestorID <<2) +lowestBitsValue(request->bank,2);
#endif

// bank privatization for 8 cores system 
#ifdef CORE8_BANK_PRIVATIZATION
	request->bankGroup = 0;
	request->bank = (request->requestorID <<1) +lowestBitsValue(request->bank,1);
#endif

// bank privatization for 16 cores system 
#ifdef CORE16_BANK_PRIVATIZATION
	request->bankGroup = 0;
	request->bank = request->requestorID;

#endif

// bank privatization for 16 cores system 
#ifdef CORE32_BANK_PRIVATIZATION
	request->bankGroup = 0;
	request->bank = request->requestorID;

#endif

	request->addressMap[Rank] = 0; //request->rank; enable for the rank-based controllers
	//request->addressMap[BankGroup] = request->bankGroup;
	request->addressMap[Bank] = request->bank;
	//request->addressMap[SubArray] = request->subArray;
}

unsigned int AddressMapping::lowestBitsValue(unsigned int bank, unsigned int bits)
{
	unsigned mask = 1;
	unsigned value;
	for(unsigned x = 0; x < bits-1 ; x++)
	{
		mask = (mask << 1)+1; 
	}
	value = mask & bank;
	//std::cout << " mask: "<<mask << " bank "<< bank << " bits "<< bits << " value "<< value;
	return value;
}

