
#include <string.h>

#include "StoreKit_functions.h"
#include "StoreKit_callbacks.h"

// definitions for stringutil declarations
typedef unsigned char       BYTE; 
typedef unsigned long       DWORD;

#include "dctypes.h"

#include "StringUtil.h"

#include "SDL_log.h"

#include <ppltasks.h>

#include <collection.h>

using namespace Platform;
using namespace Platform::Collections;
using namespace Windows::Services::Store;
using namespace concurrency;
using namespace Windows::Foundation;
using namespace Windows::Foundation::Collections;

static void *callbackObj;

// async task
// https://msdn.microsoft.com/de-de/library/hh750082.aspx

// MS Store samples
// https://github.com/Microsoft/Windows-universal-samples/tree/master/Samples/Store

class WinRTInAppPurchase
{
public:
	void WinRTInAppListItems(const char* prodIdList);

	void WinRTInAppPurchaseItem(const char* productId);

	void WinRTInAppRestorePurchasedItems();

	void WinRTInAppConvertRTString(String^ winrtString, char* cString, int maxLen);

	Platform::String^ WinRTInAppConvertCString(const char* cString);

	void WinRTInAppUpdateEncoding(TTextEncoding newEncoding);

private:

	StoreContext^ WinRTGetStoreContext();

    Windows::Services::Store::StoreContext^ storeContext = nullptr;
    
	IAsyncOperation<StoreProductQueryResult^> ^ queryResult = nullptr;

	char prodIdListCopy[4096];

	IAsyncOperation<StoreAppLicense^> ^ appLicenseResult = nullptr;

	IAsyncOperation<StorePurchaseResult^>^ storePurchaseResult = nullptr;

	String^ productIDCopy;

	TTextEncoding currEncoding = TEXT_ANSI;

	// remember all store IDs for product IDs searched for
	Map<String^, String^>^ productIdToStoreId = nullptr;
};

static WinRTInAppPurchase *instance = new WinRTInAppPurchase();

void StoreKit_SetExternalData(void* data)
{
	callbackObj = data;
}

int StoreKit_IsStoreAvailable()
{
    // Windows Store is always available
    return 1;
}

void StoreKit_EnableEvents()
{
    // dummy
}

void StoreKit_DisableEvents()
{
    // dummy
}

void StoreKit_ValidateProducts(const char* ids, TTextEncoding encoding)
{
	instance->WinRTInAppUpdateEncoding(encoding);
	instance->WinRTInAppListItems(ids);
}

void StoreKit_Purchase(const char* prodId, TTextEncoding encoding)
{
	instance->WinRTInAppUpdateEncoding(encoding);
	instance->WinRTInAppPurchaseItem(prodId);
}

void StoreKit_RestoreTransactions(TTextEncoding encoding)
{
	instance->WinRTInAppUpdateEncoding(encoding);
	instance->WinRTInAppRestorePurchasedItems();
}

int StoreKit_FinishTransaction(const char* transId, TTextEncoding encoding)
{
	instance->WinRTInAppUpdateEncoding(encoding);
	
	// dummy
	return 1;
}

StoreContext^ WinRTInAppPurchase::WinRTGetStoreContext()
{
	if (storeContext == nullptr)
	{
		storeContext = StoreContext::GetDefault();
		productIdToStoreId = ref new Map<String^, String^>();
	}

	return storeContext;
}

void WinRTInAppPurchase::WinRTInAppListItems(const char *prodIdList)
{
	prodIdListCopy[4095] = 0;
	strncpy(prodIdListCopy, prodIdList, 4095);
	
    // filter request for durables only
    auto filterList = ref new Vector<String^>({ "Durable" });

	queryResult = WinRTGetStoreContext()->GetAssociatedStoreProductsAsync(filterList);

	create_task(queryResult).then([this](StoreProductQueryResult^ result) {
		
	    if (result->ExtendedError.Value != S_OK)
	    {
	        SDL_Log("Error querying store listing: 0x%08x.\n", result->ExtendedError.Value);
	        
			// print out the exception string as well
			char exChars[4096];
			WinRTInAppConvertRTString(result->ExtendedError.Value.ToString(), exChars, 4096);

			SDL_Log("Error string querying store listing: %s.\n", exChars);
	    }
	    else
	    {
            StoreKit_ReceiveProductsStartCallback(callbackObj);
    
            int start = 0;
            int i = 0;
            int end = (int) strlen(prodIdListCopy);
            char onekey[4096];
    
            SDL_Log("Product keys to search: %s.\n", prodIdListCopy);
    
            while (i < end)
            {
                while ((i < end) && (prodIdListCopy[i] != ';'))
                {
                    i++;
                }
    
                memset(onekey, 0, 4096);
                if (i > start)
                {
                    memcpy(onekey, &prodIdListCopy[start], (i - start));
    
                    SDL_Log("One product key to search: %s.\n", onekey);
    
                    String^ rtKey = WinRTInAppConvertCString(onekey);
    
                    try
                    {
						bool itemFound = false;

						for (IIterator<IKeyValuePair<String^, StoreProduct^>^>^ iter = result->Products->First(); iter->HasCurrent; iter->MoveNext())
						{
							char idCString[4096];

							String^ id = iter->Current->Key;

							WinRTInAppConvertRTString(id, idCString, 4096);

							SDL_Log("Associated StoreProduct name=%s will be examined.\n", idCString);

							auto prodct = result->Products->Lookup(id);

							if (prodct->InAppOfferToken == rtKey)
							{
								StorePrice^ priceObj = prodct->Price;

								char name[4096];
								char desc[4096];
								char price[4096];

								WinRTInAppConvertRTString(prodct->Title, name, 4096);
								WinRTInAppConvertRTString(prodct->Description, desc, 4096);
								WinRTInAppConvertRTString(priceObj->FormattedPrice, price, 4096);

								SDL_Log("Valid product: id='%s' name='%s' description='%s' price='%s'\n",
									onekey, name, desc, price);

								StoreKit_AddValidProductCallback(onekey, name, desc, price, callbackObj);

								productIdToStoreId->Insert(prodct->InAppOfferToken, prodct->StoreId);

								itemFound = true;

								break;
							}

						}

						if (itemFound == false)
                        {
                            SDL_Log("Invalid product: id='%s'\n", onekey);
    
                            StoreKit_AddInvalidProductCallback(onekey, callbackObj);
                        }
                    }
                    catch (Platform::Exception^ exception)
                    {
                        char chars[4096];
                        WinRTInAppConvertRTString(exception->ToString(), chars, 4096);
    
                        SDL_Log("Error fetching store listing: %s.\n", chars);
                    }
                }
    
                i++;
                start = i;
            }
    
            // debug: print what we actually found

#if 1

            unsigned int productListSize;
    
            productListSize = result->Products->Size;
    
            SDL_Log("List of in app items found size: %u\n", productListSize);
    
            for (IIterator<IKeyValuePair<String^, StoreProduct^>^>^ iter = result->Products->First(); iter->HasCurrent; iter->MoveNext())
            {
                try
                {
    
                    String^ id = iter->Current->Key;
    
                    char idCString[4096];
    
                    WinRTInAppConvertRTString(id, idCString, 4096);
    
                    SDL_Log("Associated StoreProduct name=%s found.\n", idCString);
                }
                catch (Platform::Exception^ exception)
                {
                    char chars[4096];
                    WinRTInAppConvertRTString(exception->ToString(), chars, 4096);
    
                    SDL_Log("Error iterating store listing: %s.\n", chars);
                }
            }

#endif

    		StoreKit_ReceiveProductsEndCallback(callbackObj);
    	}
	}
	).then([this](task<void> t)
	{
		try {
			t.get();
			// .get() didn't throw, so we succeeded.
		}
		catch (Platform::Exception^ exception) {
			// handle error
			char exChars[4096];
			WinRTInAppConvertRTString(exception->ToString(), exChars, 4096);

			SDL_Log("Error thrown from task iterating store listing: %s.\n", exChars);
		}

	});
}

void WinRTInAppPurchase::WinRTInAppPurchaseItem(const char* productId)
{
	productIDCopy = WinRTInAppConvertCString(productId);

	String ^storeId = productIdToStoreId->Lookup(productIDCopy);
	
	storePurchaseResult = WinRTGetStoreContext()->RequestPurchaseAsync(storeId);

	create_task(storePurchaseResult).then([this](StorePurchaseResult^ res) {
		
		// do not call transaction_start() because only the purchased product will be added
		// and the callback would erase the whole list of (restored) transactions
		//
		// leave that to the RestorePurchasedItems() method
		
	    if (res->ExtendedError.Value != S_OK)
	    {
	        SDL_Log("Error purchasing item: 0x%08x.\n", res->ExtendedError.Value);
	        
			// print out the exception string as well
			char exChars[4096];
			WinRTInAppConvertRTString(res->ExtendedError.Value.ToString(), exChars, 4096);

			SDL_Log("Error string purchasing item: %s.\n", exChars);
	    }
	    else
	    {
            try {
                char idCString[4096];
                char transIDCString[4096];
    
                WinRTInAppConvertRTString(productIDCopy->ToString(), idCString, 4096);
    
                transIDCString[0] = 0;
                strcat(transIDCString, "trID_");
                strcat(transIDCString, idCString);
                
                switch (res->Status)
                {
                case StorePurchaseStatus::AlreadyPurchased:
                    SDL_Log("You already bought this AddOn.");
                    StoreKit_AddTransactionCallback(transIDCString, idCString, "purchased", callbackObj);
                    break;
                case StorePurchaseStatus::Succeeded:
                    SDL_Log("AddOn purchase succesful.");
                    StoreKit_AddTransactionCallback(transIDCString, idCString, "purchased", callbackObj);
                    break;
                case StorePurchaseStatus::NotPurchased:
                    SDL_Log("AddOn purchase unsuccesful, status NotPurchased.");
                    StoreKit_AddTransactionCallback(transIDCString, idCString, "failed", callbackObj);
                    break;
                case StorePurchaseStatus::NetworkError:
                    SDL_Log("AddOn purchase unsuccesful, status NetworkError.");
                    StoreKit_AddTransactionCallback(transIDCString, idCString, "failed", callbackObj);
                    break;
                case StorePurchaseStatus::ServerError:
                    SDL_Log("AddOn purchase unsuccesful, status ServerError.");
                    StoreKit_AddTransactionCallback(transIDCString, idCString, "failed", callbackObj);
                    break;
                default:
                    break;
                }
            }
            catch (Platform::Exception^ exception)
            {
                char chars[4096];
                char idCString[4096];
                char transIDCString[4096];
    
                WinRTInAppConvertRTString(exception->ToString(), chars, 4096);
                WinRTInAppConvertRTString(productIDCopy->ToString(), idCString, 4096);
    
                transIDCString[0] = 0;
                strcat(transIDCString, "trID_");
                strcat(transIDCString, idCString);
    
                SDL_Log("Error purchasing item: %s.\n", chars);
    
                StoreKit_AddTransactionCallback(transIDCString, idCString, "failed", callbackObj);
            }
    
            StoreKit_ReceiveTransactionsEndCallback(callbackObj);
        }
	}
	).then([this](task<void> t)
	{
		try {
			t.get();
			// .get() didn't throw, so we succeeded.
		}
		catch (Platform::Exception^ exception) {
			// handle error
			char exChars[4096];
			WinRTInAppConvertRTString(exception->ToString(), exChars, 4096);

			SDL_Log("Error thrown from task purchasing an item: %s.\n", exChars);
		}

	});
}

void WinRTInAppPurchase::WinRTInAppRestorePurchasedItems()
{
	appLicenseResult = WinRTGetStoreContext()->GetAppLicenseAsync();

	create_task(appLicenseResult).then([this](StoreAppLicense^ lic) {

		unsigned int addOnLicSize;
		
		bool success = true;

		StoreKit_ReceiveTransactionsStartCallback(callbackObj);

		addOnLicSize = lic->AddOnLicenses->Size;

		SDL_Log("List of active in app items size: %u\n", addOnLicSize);

		for (IIterator<IKeyValuePair<String^, StoreLicense^>^>^ iter = lic->AddOnLicenses->First(); iter->HasCurrent; iter->MoveNext())
		{
			try
			{

				String^ id = iter->Current->Key;

				auto productLicense = lic->AddOnLicenses->Lookup(id);

				char idCString[4096];

				WinRTInAppConvertRTString(productLicense->InAppOfferToken, idCString, 4096);

				char transIDCString[4096];
				transIDCString[0] = 0;
				strcat(transIDCString, "trID_");
				strcat(transIDCString, idCString);

				SDL_Log("Item id=%s was previously purchased.\n", idCString);

				StoreKit_AddTransactionCallback(transIDCString, idCString, "restored", callbackObj);
			}
			catch (Platform::Exception^ exception)
			{
				char chars[4096];
				WinRTInAppConvertRTString(exception->ToString(), chars, 4096);

				SDL_Log("Error fetching store listing: %s.\n", chars);

				success = false;
			}
		}

		StoreKit_ReceiveTransactionsEndCallback(callbackObj);

		StoreKit_RestoreFinishedCallback(callbackObj, (success == true) ? 0 : 1);
	}
	).then([this](task<void> t)
	{
		try {
			t.get();
			// .get() didn't throw, so we succeeded.
		}
		catch (Platform::Exception^ exception) {
			// handle error
			char exChars[4096];
			WinRTInAppConvertRTString(exception->ToString(), exChars, 4096);

			SDL_Log("Error thrown from task trying to restore purchased items: %s.\n", exChars);
		}

	});
}

void WinRTInAppPurchase::WinRTInAppConvertRTString(String^ winrtString, char* cString, int maxLen)
{
	const unsigned int resultLen = winrtString->Length();
	const wchar_t* wide_chars = winrtString->Data();
	memset(cString, 0, maxLen);
	if (currEncoding == TEXT_ANSI)
	{
		// convert to current locale and hope for the best
		wcstombs(cString, wide_chars, (maxLen - 1));
	}
	else
	{
		// convert to UTF-8 with hopefully no loss
		Utf8String tmpStr;
		size_t tmpLength;
		
		tmpStr = StringUtil::WideToUtf8(wide_chars);
		tmpLength = maxLen;
		if (tmpStr.length() < maxLen)
		{
			tmpLength = tmpStr.length();
		}

		memcpy(cString, tmpStr.c_str(), tmpLength);
	}
}

Platform::String^ WinRTInAppPurchase::WinRTInAppConvertCString(const char* cString)
{
	std::string s_str;
	std::wstring wid_str;

	s_str = std::string(cString);

	if (currEncoding == TEXT_ANSI)
	{
		// simply transfer to wide string
		wid_str = std::wstring(s_str.begin(), s_str.end());
	}
	else
	{
		// convert UTF-8 to wide string
		wid_str = StringUtil::Utf8ToWide(s_str);
	}

	const wchar_t* w_char = wid_str.c_str();
	Platform::String^ p_string = ref new Platform::String(w_char);

	return p_string;
}

void WinRTInAppPurchase::WinRTInAppUpdateEncoding(TTextEncoding newEncoding)
{
	currEncoding = newEncoding;
}
