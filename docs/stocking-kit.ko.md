# RE6 Wardrobe 스타킹 키트

스타킹 키트로 RE6 Wardrobe의 스타킹에 직접 만든 내용을 추가합니다.

- **직물**: 니트나 새틴처럼 전체를 덮는 직물입니다. 패널의 **Fabric** 목록에 나타납니다.
- **무늬**: 레이스나 별처럼 직물 위에 얹는 무늬입니다. **Pattern** 목록에 나타납니다.
- **의상**: 아직 스타킹 데이터가 없는 의상의 데이터를 만들어 **Stockings** 항목이 보이게 합니다.

키트는 PC에서 실행되며 게임 폴더의 `Wardrobe` 폴더에 파일을 씁니다. 게임 쪽에는 RE6 Wardrobe 말고 필요한 것이 없습니다.

## 준비물

- [Python](https://www.python.org/downloads/) 3.11 이상과 [uv](https://docs.astral.sh/uv/getting-started/installation/)
- RE6 Wardrobe 소스 폴더. 키트는 그 안의 `tools\re6_stocking_kit.py`입니다.
- 의상을 추가할 때만: `c++`로 실행되는 C++ 컴파일러(예: [MSYS2](https://www.msys2.org/)의 g++). 소스 폴더에서 `c++ -std=c++17 -O2 tools/parts_host.cpp -o build/parts_host`로 도우미를 한 번 빌드합니다.

소스 폴더에서 터미널을 엽니다. 이 설명서의 모든 명령은 다음으로 시작합니다.

```
uv run -q --with numpy,pillow,scipy python tools/re6_stocking_kit.py
```

이 설명서에서는 이것을 `kit`으로 씁니다. 처음 실행할 때 Python 패키지를 받느라 1분쯤 걸릴 수 있습니다.

## 맵

직물이나 무늬는 한 폴더에 든 다음 이름의 8비트 회색조 PNG 파일 세 개입니다.

| 파일 | 검정 | 흰색 |
|---|---|---|
| `opacity.png` | 뚫림: 피부가 보임 | 촘촘함: 직물이 피부를 가림 |
| `height.png` | 가장 낮음 | 가장 높음(도드라진 실, 자수) |
| `gloss.png` | 무광 | 광택 |

중간 회색 opacity는 비치는 직물입니다. 조명이나 그림자를 맵에 그려 넣지 마세요. 게임이 비춥니다.

- **정사각형, 같은 크기**: 세 맵은 크기가 같고, 256~4096 사이의 2의 거듭제곱입니다. 1024 × 1024를 권장합니다.
- **회색조**: RGB 파일은 모든 픽셀이 회색일 때만 받습니다.
- **이어지는 타일**: 타일은 다리 둘레와 길이 방향으로 반복됩니다. 첫 행과 마지막 행, 첫 열과 마지막 열이 같아야 합니다. 다르면 이음매가 보이므로 키트가 경고합니다.

### 반복

`--repeat AROUND HEIGHT`는 타일을 다리에 까는 방식입니다.

- `AROUND`: 다리 둘레의 타일 개수입니다. 정수여야 하며, 아니면 다리 뒤에서 무늬가 끊깁니다.
- `HEIGHT`: 다리 길이 방향으로 타일 하나의 길이입니다(모델 단위, 대략 cm).

기본값은 `6 6`입니다. 큰 무늬는 `4 9`나 `3 12`처럼 둘레 개수를 줄이고 길이를 늘립니다.

그 밖의 옵션:

- `--relief`: 표면 요철의 높이입니다. 기본값 0.02이며, 도드라진 자수나 굵은 실은 0.03~0.10을 씁니다.
- `--denier`, `--gloss`(직물만): 패널이 시작하는 데니어와 광택입니다. 기본값은 20과 1.0입니다.

## 직물이나 무늬 추가

1. 게임을 종료합니다.
2. `opacity.png`, `height.png`, `gloss.png`를 한 폴더에 넣습니다. 예: `C:\maps\my-silk`.
3. `--lib`에 게임 폴더의 `Wardrobe\_stockings_lib`를 주고 실행합니다.

   ```
   kit add-base "my silk" --maps C:\maps\my-silk --denier 30 --gloss 1.5 --lib "C:\...\Resident Evil 6\Wardrobe\_stockings_lib"
   kit add-pattern "my roses" --maps C:\maps\my-roses --repeat 3 12 --relief 0.03 --lib "C:\...\Resident Evil 6\Wardrobe\_stockings_lib"
   ```

   이름은 패널에 표시되는 이름입니다. 영문, 숫자, 공백, `-`, `_`를 쓸 수 있고 내장 이름은 쓸 수 없습니다. 같은 이름으로 다시 추가하면 바뀝니다.
4. 게임을 실행합니다. 패널 목록에 새 항목이 나타납니다.

무늬는 직물 위에 무늬만 그립니다. `opacity.png`의 가장 낮은 값을 바탕으로 보고 지우므로, 무늬의 바탕은 검정이나 고른 회색이면 됩니다.

`kit remove "my silk" --lib ...`로 추가한 것을 다시 뺍니다. RE6 Wardrobe를 업데이트하면 `_stockings_lib`가 바뀌므로, 그 뒤에 `add-base`, `add-pattern` 명령을 한 번 더 실행합니다.

## 의상 추가

1. 의상의 피부 맵과 옷을 봅니다.

   ```
   kit inspect Ada Omake00 --game "C:\...\Resident Evil 6"
   ```

   캐릭터와 의상 이름은 Wardrobe 탭의 이름입니다(`Omake00`은 Extra 1). 키트는 피부 맵마다 모델이 그 맵에 그리는 높이(발이 0)를, 옷마다 가장 낮은 높이를 보여 줍니다.
2. 데이터를 만듭니다.

   ```
   kit add-costume Ada Omake00 --texture data\chara\pl\pl0600\model\pl0690_16_arm_BM --hem 92 --below 98 --game "C:\...\Resident Evil 6" --out "C:\...\Resident Evil 6\Wardrobe\_parts"
   ```

   - `--texture`: 다리가 든 피부 맵입니다. `inspect`가 보여 준 그대로 씁니다.
   - `--hem`: 다리 위에서 가장 낮은 옷 가장자리입니다. 사이하이의 윗단은 그보다 조금 아래에서 시작합니다.
   - `--below`: 맵에 팔이나 몸통도 들어 있을 때 씁니다. 이 높이(엉덩이)보다 아래만 다리로 봅니다.

   맵에 발이 있으면 패널에 **Feet: Footless**가 나타납니다. 맵에서 두 다리가 만나는 곳이 있으면 크로치리스 밴드의 개방부도 동작합니다.
3. 게임을 실행하고 그 의상을 고릅니다. 스타킹을 입히고 무늬를 *hoop stripe*, *back seam* 순으로 바꿔 봅니다. 다리에만 줄무늬가 있는지, 줄이 수평인지, 솔기가 다리 뒤 가운데로 내려오는지 확인합니다.

한계: 데이터는 원래 의상용이며, 의상 모드는 자기 다리를 그대로 씁니다. 굽 높은 신발을 신는 의상은 `--ankle-from`이 필요할 수 있습니다(`kit add-costume -h`).
