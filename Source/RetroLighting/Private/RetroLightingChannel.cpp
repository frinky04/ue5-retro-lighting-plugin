#include "RetroLightingChannel.h"

#include "Materials/MaterialParameterCollection.h"

namespace RetroLightingChannel
{
	const TCHAR* GetCollectionPath()
	{
		return TEXT("/RetroLighting/MPC_RetroLightData.MPC_RetroLightData");
	}

	FName GetMetaParamName()
	{
		static const FName Name(TEXT("RetroMeta"));
		return Name;
	}

	static const TArray<FName>& GetLightRowParamNames()
	{
		static const TArray<FName> Names = []
		{
			TArray<FName> Result;
			Result.Reserve(MAX_RETRO_LIGHTS * RETRO_LIGHT_DATA_ROWS);
			for (int32 Entry = 0; Entry < MAX_RETRO_LIGHTS; ++Entry)
			{
				for (int32 Row = 0; Row < RETRO_LIGHT_DATA_ROWS; ++Row)
				{
					Result.Add(FName(*FString::Printf(TEXT("RetroLight%02d_R%d"), Entry, Row)));
				}
			}
			return Result;
		}();
		return Names;
	}

	const FName& GetLightRowParamName(int32 Entry, int32 Row)
	{
		return GetLightRowParamNames()[Entry * RETRO_LIGHT_DATA_ROWS + Row];
	}

	bool ValidateCollection(const UMaterialParameterCollection* Collection, FString& OutError)
	{
		if (!Collection)
		{
			OutError = TEXT("collection is null");
			return false;
		}
		// Scalars pack into Vectors[] ahead of the vector parameters and would
		// shift every index the generated shader code uses.
		if (Collection->ScalarParameters.Num() != 0)
		{
			OutError = FString::Printf(TEXT("collection has %d scalar parameter(s); it must have none"),
				Collection->ScalarParameters.Num());
			return false;
		}
		if (Collection->VectorParameters.Num() != NumVectorParameters())
		{
			OutError = FString::Printf(TEXT("collection has %d vector parameter(s), expected %d"),
				Collection->VectorParameters.Num(), NumVectorParameters());
			return false;
		}
		if (Collection->VectorParameters[0].ParameterName != GetMetaParamName())
		{
			OutError = FString::Printf(TEXT("vector parameter 0 is '%s', expected '%s'"),
				*Collection->VectorParameters[0].ParameterName.ToString(), *GetMetaParamName().ToString());
			return false;
		}
		for (int32 Entry = 0; Entry < MAX_RETRO_LIGHTS; ++Entry)
		{
			for (int32 Row = 0; Row < RETRO_LIGHT_DATA_ROWS; ++Row)
			{
				const int32 Index = 1 + Entry * RETRO_LIGHT_DATA_ROWS + Row;
				const FName& Expected = GetLightRowParamName(Entry, Row);
				if (Collection->VectorParameters[Index].ParameterName != Expected)
				{
					OutError = FString::Printf(TEXT("vector parameter %d is '%s', expected '%s'"),
						Index, *Collection->VectorParameters[Index].ParameterName.ToString(), *Expected.ToString());
					return false;
				}
			}
		}
		return true;
	}
}
