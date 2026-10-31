# Creation Kit setup, step by step (TESTING.md Level 3)

คู่มือนี้เขียนเป็นภาษาไทยสำหรับเจ้าของโปรเจกต์ ส่วนชื่อปุ่ม เมนู และ ID
ใน Creation Kit (CK) จะคงเป็นภาษาอังกฤษตามที่เห็นบนหน้าจอ

ทำทีละส่วน ทดสอบในเกมให้ผ่านก่อน แล้วค่อยไปส่วนถัดไป:

- **ส่วน A: quest `DPLC_Controller`** (เอกสารนี้) ทำให้ระบบทำงานเองโดยไม่ต้องพิมพ์ Tick
  และมี SOS พร้อมจุดหมายบนแผนที่ งานใน CK มีแค่สร้าง quest ไม่ต้องสร้าง cell
- ส่วน B: กล่อง convoy (ConvoyCrate) ที่สร้างได้ใน workshop
- ส่วน C: terminal ของ C.H.A.S.E. ใช้ข้อความจาก `docs/CHASE_TERMINAL.md` ตามต้นฉบับทุกตัวอักษร
- ส่วน D: เก็บพิกัดจริงของถนนในเกม และใส่ `form` ใน `roads.json`

กฎ: ห้ามแก้ record ของเกม (vanilla) ใน `DPLC.esp` ทุกอย่างในคู่มือนี้เป็น record ใหม่
หรือแค่ "อ้างถึง" ของเกม ไม่ได้แก้ของเกม

ถ้าหน้าจอไม่ตรงกับที่เขียน ให้ถ่ายรูปหน้าจอส่งมา

---

## ก่อนเริ่ม

1. Vortex ต้องติดตั้ง mod `DPLC-0.1.0` เวอร์ชันล่าสุดแล้ว (มี `Scripts\DPLC\*.pex` และ
   `Scripts\Source\User\DPLC\*.psc`)
2. ห้าม compile script ใน CK (ปุ่ม Compile หรือ "Edit Source" แล้วกดเซฟ) เพราะ CK
   หา script ของ F4SE ไม่เจอ ให้ผม compile ด้วย `xmake dplc-papyrus` แทน

## A0. เปิด CK และโหลด Fallout4.esm

1. Steam → Library → **Fallout 4: Creation Kit** → **Play**
2. ถ้ามีกล่องถามเรื่องแตกไฟล์ script (extract scripts) กด **Yes** ได้ ไม่มีผลกับ mod
3. เมนู **File → Data...**
4. ในรายการ ดับเบิลคลิก **Fallout4.esm** ให้มีเครื่องหมาย ✓ หน้าชื่อ
   - ไม่ต้องติ๊กไฟล์อื่น และไม่ต้องกด "Set as Active File"
5. กด **OK** รอโหลด 1–5 นาที
6. ถ้ามีหน้าต่าง Warnings เด้งขึ้นมา กด **Yes to All**

## A1. (ไม่ต้องทำแล้ว)

เดิมขั้นนี้คือสร้าง holding cell และ marker ของ SOS ใน CK ตอนนี้ script
`DPLC:Controller` สร้าง marker เองตอนเกิด SOS ครั้งแรก (จาก `XMarkerHeading`
ของเกม ข้าง `SanctuaryWorkshopREF`) จึงไม่ต้องสร้าง cell เลย

**ห้ามแตะ cell ของเกม** ใน Cell View หรือหน้าต่าง Cell (World → Cells) ถ้าเผลอเปิด
ให้ปิดด้วย Cancel หรือ X

## A2. Quest `DPLC_Controller`

### A2.1 สร้าง quest

1. Object Window → ต้นไม้ด้านซ้าย **Character → Quest**
2. คลิกขวาที่รายการด้านขวา → **New**
3. แท็บ **Quest Data**:
   - **ID:** `DPLC_Controller`
   - **Quest Name:** `DPLC Convoy SOS` (ชื่อชั่วคราว แสดงใน Pip-Boy ตอนมี SOS
     writer เปลี่ยนทีหลังได้)
   - **Type:** `Misc` (หรือ Miscellaneous)
   - **Priority:** `50`
   - ติ๊ก **Start Game Enabled**
   - **ไม่**ติ๊ก **Run Once**
4. ถ้า CK ถามว่าจะสร้าง quest ใหม่ไหม กด **Yes**

### A2.2 Alias `SOSTarget`

1. แท็บ **Quest Aliases** → คลิกขวาที่รายการว่าง → **New Reference Alias**
2. ตั้งค่า:
   - **Alias Name:** `SOSTarget`
   - ติ๊ก **Optional**
   - ติ๊ก **Allow Disabled**
   - **Fill Type:** เลือก **Specific Reference** แล้วปล่อยว่าง (NONE)
   - กด **OK**

### A2.3 Objective 10

1. แท็บ **Quest Objectives** → คลิกขวาที่รายการ objective → **New**
2. ตั้งค่า:
   - **Objective Index:** `10`
   - **Display Text:** `Answer the convoy's distress call`
3. ช่อง **Target** ด้านล่าง คลิกขวา → **New** → **Target Alias:** `SOSTarget`
4. กด **OK** ปิดหน้าต่าง quest เพื่อบันทึก quest ก่อนผูก script

### A2.4 ผูก script และใส่ค่า property

1. ดับเบิลคลิก `DPLC_Controller` เปิดใหม่ → แท็บ **Scripts**
2. กด **Add** → พิมพ์ `DPLC:Controller` ในช่องค้นหา → เลือก → **OK**
3. เลือก `DPLC:Controller` ในรายการ → กด **Properties**
4. กด **Auto-Fill All** ค่าเหล่านี้จะถูกเติมให้เอง:
   `XMarkerHeading`, `LvlRaider`, `LvlGunner`, `ActorTypeHuman`, `ActorTypeSuperMutant`
5. ใส่ค่าที่เหลือด้วยมือ คลิกชื่อ property แล้วเลือกค่าทางขวา:

   | Property | ค่า |
   |---|---|
   | `SOSAlias` | Quest `DPLC_Controller`, Alias `SOSTarget` |
   | `LvlSuperMutant` | `LvlSupermutantMixed` |
   | `LvlBrahmin` | `EncBrahminPack` |
   | `LvlConvoyGuard` | `LvlMinuteman` |
   | `RedFlareExplosion` | `FlareGunExplosionNEW` (ไม่ใส่ก็ได้) |
   | `GreenFlareExplosion` | เว้นว่าง (พลุสีเขียวเป็นงาน VFX ที่ต้องให้คนทำ) |
   | `RadioSOSSound` | เว้นว่าง |

   property ที่มีค่าตั้งต้นอยู่แล้ว (`AttackersMin`, `TickSeconds` ฯลฯ) ไม่ต้องแตะ
6. กด **OK** (ปิด Properties) → **OK** (ปิด quest)

## A3. Save

1. เมนู **File → Save**
2. ตั้งชื่อ `DPLC.esp` → **Save** ไฟล์จะไปอยู่ที่ `Fallout 4\Data\DPLC.esp`
3. ปิด CK
4. บอกผม แล้วผมจะเช็กว่าใน esp มีแต่ record ใหม่ ไม่มีการแก้ record ของเกม

## A4. เปิดใช้ esp และทดสอบ

1. Vortex → แท็บ **Plugins** → หา `DPLC.esp` → **Enable**
   - ไฟล์นี้ CK สร้างไว้ตรงๆ ใน Data Vortex จึงไม่ได้จัดการเอง ซึ่งไม่เป็นไรระหว่างพัฒนา
2. เข้าเกมผ่าน F4SE แล้วโหลด save ทดสอบ เช่น Save70
3. เปิดคอนโซล → `sqv DPLC_Controller`
   ควรเห็น quest **running** และ property ของ `DPLC:Controller` มีค่าตามข้างบน
4. `cgf "DPLC:Debug.SendTestConvoy" "sanctuary" "castle"`
5. กด `T` รอ 6–12 ชั่วโมง **ไม่ต้องพิมพ์ Tick** ภายในไม่กี่วินาทีหลังรอเสร็จ ควรมีข้อความ
   convoy ขึ้นมุมซ้ายบนเอง
6. ถ้าเกิด SOS ควรมีกล่องข้อความ SOS และ objective
   **"Answer the convoy's distress call"** พร้อมจุดหมายบนแผนที่

ข้อจำกัดตอนนี้: พิกัดถนนใน `roads.json` ยังเป็นค่าชั่วคราว และค่า z = 0 จุดหมายของ SOS
จึงอาจอยู่ผิดที่หรือจมใต้ดิน ส่วนนี้แค่ทดสอบว่ามีจุดหมายขึ้นบนแผนที่ การต่อสู้แบบ 3D
ค่อยทดสอบหลังเก็บพิกัดจริงในส่วน D

---

# ส่วน B: กล่อง convoy (สร้างได้ใน workshop)

ผลลัพธ์: ผู้เล่นสร้าง "Convoy Crate" ได้ใน workshop ของ settlement ไหนก็ได้
(Furniture → Containers) กดใช้แล้วมีเมนู 4 ปุ่ม: ส่ง convoy, เปลี่ยนปลายทาง,
เปิดกล่อง, ยกเลิก กล่องรู้เองว่าอยู่ settlement ไหน ไม่ต้องตั้งค่าอะไรต่อกล่อง

ทุกอย่างในส่วนนี้เป็น record ใหม่ หรือก๊อปจากของเกมด้วยคำสั่ง **Duplicate**
(ได้ record ใหม่ ของเดิมไม่ถูกแก้)

## B0. เปิด CK พร้อม DPLC.esp

1. **File → Data...**
2. ดับเบิลคลิก **Fallout4.esm** ให้มี ✓
3. ดับเบิลคลิก **DPLC.esp** ให้มี ✓ แล้วกด **Set as Active File**
   (ครั้งนี้ต้องกด เพื่อให้ของใหม่บันทึกลง DPLC.esp)
4. **OK** แล้วรอโหลด

## B1. เมนู 4 ปุ่ม (Message)

1. Object Window → **Miscellaneous → Message** → คลิกขวารายการด้านขวา → **New**
2. ตั้งค่า:
   - **ID:** `DPLC_ConvoyCrateMenu` (ต้องสะกดตรงนี้ เพื่อให้ Auto-Fill หาเจอ)
   - **Message Text:** `C.H.A.S.E. supply crate.` (ข้อความชั่วคราว เปลี่ยนทีหลังได้)
   - ติ๊ก **Message Box** (ถ้าไม่ติ๊ก ข้อความจะขึ้นมุมจอแทนกล่องที่มีปุ่ม)
3. ช่อง **Menu Buttons**: คลิกขวา → **New** ทีละปุ่ม **เรียงตามลำดับนี้**
   (script ใช้ลำดับปุ่ม 0–3):
   1. `Dispatch convoy`
   2. `Change destination`
   3. `Open crate`
   4. `Cancel`
4. **OK**

## B2. ตัวกล่อง (Container)

1. Object Window → **WorldObjects → Container**
2. ช่อง **Filter** พิมพ์ `FootLocker01`
3. คลิกขวาที่ **FootLocker01** → **Duplicate**
   จะได้แถวใหม่ชื่อประมาณ `FootLocker01DUPLICATE001`
4. ดับเบิลคลิก**แถวใหม่ที่ก๊อปมา** (ห้ามเปิดตัวเดิม)
5. ตั้งค่า:
   - **ID:** `DPLC_ConvoyCrate`
   - **Name:** `Convoy Crate` (ชื่อชั่วคราว เปลี่ยนทีหลังได้)
   - ถ้ารายการของในกล่อง (Inventory) มีของอยู่ ให้คลิกขวาลบออกให้ว่าง
6. ช่อง **Scripts** (ในหน้าต่างเดียวกัน) → **Add** → พิมพ์ `DPLC` → เลือก
   **DPLC:ConvoyCrate** → **OK**
7. เลือก `DPLC:ConvoyCrate` → **Properties** → **Auto-Fill All**
   `DPLC_ConvoyCrateMenu` ต้องเลิกเป็นสีแดง ค่าอื่นไม่ต้องแตะ
8. **OK** (Properties) → **OK** (Container)
   - ถ้า CK ถามว่าจะสร้าง object ใหม่ไหมเพราะเปลี่ยน ID ให้ตอบ **No**
     (แค่เปลี่ยนชื่อตัวที่ก๊อปมา)

## B3. สูตรสร้างใน workshop (Constructible Object)

1. Object Window → **Items → Constructible Object**
2. ช่อง **Filter** พิมพ์ `workshop_co_FootLocker01`
3. คลิกขวา **workshop_co_FootLocker01** → **Duplicate**
4. ดับเบิลคลิก**แถวใหม่ที่ก๊อปมา**
5. ตั้งค่า:
   - **ID:** `DPLC_co_ConvoyCrate`
   - **Created Object:** `DPLC_ConvoyCrate` (ใช้ Filter หรือพิมพ์ชื่อใน dropdown)
   - ช่องอื่นคงไว้ตามที่ก๊อปมา: Workbench Keyword, Category
     `WorkshopRecipeFilterFurniture02Containers`, วัตถุดิบ Steel 2 / Wood 4
6. **OK** (ถ้าถามเรื่องสร้าง object ใหม่ ตอบ **No** เหมือนเดิม)

## B4. Save

1. **File → Save** (บันทึกลง DPLC.esp เพราะตั้งเป็น Active File แล้ว)
2. ปิด CK แล้วบอกผม ผมจะตรวจ esp ว่ามีแต่ record ใหม่

## B5. ทดสอบในเกม

1. ไปที่ Sanctuary เข้าโหมด workshop → **Furniture → Containers** → **Convoy Crate**
2. วางกล่อง ออกจากโหมด workshop
3. กดใช้กล่อง → มุมจอขึ้น "Destination: not set" และเมนู 4 ปุ่ม
4. **Open crate** → ใส่ของ เช่น กระสุน ยา
5. กดใช้กล่องอีกครั้ง → **Change destination** จนขึ้น "Destination: Red Rocket Truck Stop"
6. **Dispatch convoy** → ควรขึ้น "Convoy #… departs for Red Rocket Truck Stop."
7. เดินเล่นหรือรอ (ระบบเดินเวลาเอง) เมื่อขึ้นว่าส่งถึง ของควรอยู่ใน workbench ของ Red Rocket

## B6. เมนูเลือกปลายทางแบบ dynamic

ปุ่ม "Change destination" เปิดเมนูรายชื่อ settlement ที่ส่งไปได้ **ตอนนั้น**
(ไม่รวม settlement ที่กล่องตั้งอยู่) รายชื่อมาจาก `roads.json` ตอนเกมรัน
เพิ่ม/ลบ settlement ภายหลังไม่ต้องกลับมาแก้ CK (ได้สูงสุด 9 แห่งต่อหน้า)
และเมนูหลักแสดงปลายทางปัจจุบันด้วย

ชื่อบนปุ่มใช้ตัวแทน `<Alias=...>` ที่ script เติมชื่อจริงให้ตอนเปิดเมนู
**ลำดับการสร้าง alias สำคัญ** (script อ้างถึงตามลำดับ)

เปิด CK แบบ B0 (Fallout4.esm + DPLC.esp เป็น Active File)

### B6.1 ตัวนับ (Actor Value)

CK รุ่นนี้เลือก Global ในเงื่อนไขของปุ่มไม่ได้ จึงใช้ Actor Value บนตัวผู้เล่นแทน

1. Object Window → **Miscellaneous → Actor Value** → คลิกขวา → **New**
2. **ID:** `DPLC_DestinationSlots` (ชื่ออื่นไม่ได้ เพื่อให้ Auto-Fill หาเจอ)
   ช่องอื่นปล่อยตามค่าตั้งต้น → **OK**

(ถ้าเคยสร้าง Global `DPLC_DestinationCount` ไว้ ไม่ได้ใช้แล้ว คลิกขวา → Delete ได้)

### B6.2 ช่องชื่อ 10 ช่องใน quest

1. ดับเบิลคลิก quest **DPLC_Controller** → แท็บ **Quest Aliases**
2. คลิกขวาในตาราง → **New Location Alias** ทำ 10 ครั้ง **ตามลำดับนี้**:
   `DestSlot1`, `DestSlot2`, `DestSlot3`, `DestSlot4`, `DestSlot5`, `DestSlot6`,
   `DestSlot7`, `DestSlot8`, `DestSlot9`, `DestChosen`
3. แต่ละช่อง: พิมพ์ **Alias Name**, ติ๊ก **Optional**, ช่องเติมค่า (fill) ปล่อยว่าง
   แบบเดียวกับ SOSTarget → **OK**
4. ตารางควรมี 11 แถว: SOSTarget แล้วตามด้วย 10 ช่องเรียงตามลำดับข้างบน → **OK**

### B6.3 เมนูหลักแสดงปลายทาง

1. เปิด Message **DPLC_ConvoyCrateMenu**
2. **Owner Quest:** `DPLC_Controller`
3. **Message Text:** แก้เป็น 2 บรรทัด (กด Enter ขึ้นบรรทัดใหม่):
   ```
   C.H.A.S.E. supply crate.
   Destination: <Alias=DestChosen>
   ```
4. ปุ่มเดิมไม่ต้องแตะ → **OK**

### B6.4 เมนูรายชื่อปลายทาง

1. Object Window → **Miscellaneous → Message** → คลิกขวา → **New**
2. **ID:** `DPLC_ConvoyDestinationMenu`, ติ๊ก **Message Box**,
   **Owner Quest:** `DPLC_Controller`, **Message Text:** `Choose a destination.`
3. **Menu Buttons** เพิ่ม 10 ปุ่ม **ตามลำดับ** (Item Text):
   `<Alias=DestSlot1>` ... `<Alias=DestSlot9>` แล้ว `Back`
4. **เงื่อนไขซ่อนช่องว่าง** ทำกับ 9 ปุ่มแรก (Back ไม่ต้อง):
   เลือกปุ่ม → ใต้ **Item Conditions** กด **New** →
   - **Condition Function:** `GetValue`
   - **Parameters** (ปุ่ม INVALID): เลือก Actor Value `DPLC_DestinationSlots`
   - **Run on:** `Subject` (ผู้เล่น)
   - **Comparison:** `>`
   - **Value:** เลข index ของปุ่มนั้น (Index 0 → `0`, Index 1 → `1`, ..., Index 8 → `8`)
   - **OK**
5. **OK**

### B6.5 ผูกกับกล่อง

1. WorldObjects → Container → **DPLC_ConvoyCrate** → Scripts →
   `DPLC:ConvoyCrate` → **Properties** → **Auto-Fill All**
   ต้องไม่มีสีแดง (`DPLC_ConvoyDestinationMenu`, `DPLC_DestinationSlots`,
   `DPLC_Controller` ถูกเติม) → **OK** → **OK**
   (ถ้ายังเห็น property ชื่อ `DPLC_DestinationCount` แปลว่า CK ยังจำ script
   ตัวเก่า: Save, ปิด CK, เปิดใหม่ แล้วทำข้อนี้อีกครั้ง)
2. **File → Save** แล้วปิด CK

## E. สงคราม รอบ 1 (Phase 2, docs/PHASE2_DESIGN.md)

เมนูตอนศัตรูบุกกลับ: เลือก **Defend** (ทหารรักษาการณ์สู้) หรือ **Withdraw** (ถอนทัพ)
ยังไม่ทำส่วนนี้ mod ก็ใช้ได้ แค่ขึ้นข้อความแจ้งแล้วทหารสู้เอง

⚠️ **ห้ามทำ A0-A4 อีก** (นั่นสำหรับครั้งแรกเท่านั้น ถ้าทำซ้ำจะได้ quest ใหม่ที่ว่างเปล่า)
เปิด CK แบบ **B0** เท่านั้น: File → Data → ✓ Fallout4.esm, ✓ DPLC.esp →
เลือก DPLC.esp → **Set as Active File** → OK แล้วข้ามมาที่ E1 เลย

### E1. ช่องชื่อเขตใน quest
1. ดับเบิลคลิก quest **DPLC_Controller** → แท็บ **Quest Aliases**
2. คลิกขวาในตาราง → **New Location Alias**
3. **Alias Name:** `WarSector`, ติ๊ก **Optional**, ช่องเติมค่าปล่อยว่าง → **OK**
4. ตารางควรมี 12 แถว: แถวสุดท้ายคือ `WarSector` → **OK**

### E2. เมนูศัตรูบุก (Message)
1. Object Window → **Miscellaneous → Message** → คลิกขวา → **New**
2. **ID:** `DPLC_ZoneAttackMenu`, ติ๊ก **Message Box**, **Owner Quest:** `DPLC_Controller`
3. **Message Text** (3 บรรทัด กด Enter ขึ้นบรรทัดใหม่):
   ```
   C.H.A.S.E. war alert.
   Counterattack on <Alias=WarSector>.
   Hold chance %.0f percent. Fight in %.1f hours.
   ```
4. **Menu Buttons** เพิ่ม 2 ปุ่ม **ตามลำดับ**: `Defend` แล้ว `Withdraw` (ไม่ต้องใส่เงื่อนไข)
5. **OK**

### E3. ผูกกับ script
1. quest **DPLC_Controller** → แท็บ **Scripts** → `DPLC:Controller` → **Properties**
2. เลือก `DPLC_ZoneAttackMenu` → **Edit Value** → เลือก `DPLC_ZoneAttackMenu` → **OK** → **OK**
3. **File → Save** แล้วปิด CK แล้วบอก Claude (จะเปลี่ยน QUEST_VERSION เป็น 3 ให้ quest รับช่องใหม่)

## F. คุ้มกันขบวน รอบ 2 (Phase 2)

⚠️ เปิด CK แบบ **B0** เท่านั้น (ห้ามทำ A0-A4) แล้วทำตามนี้

### F1. ตู้อุปกรณ์คุ้มกัน (Container)
1. Object Window → **WorldObjects → Container** → Filter พิมพ์ `FootLocker01`
2. คลิกขวาที่ **FootLocker01** → **Duplicate**
3. ดับเบิลคลิก**แถวใหม่ที่ก๊อปมา** (ห้ามเปิดตัวเดิม)
4. **ID:** `DPLC_EscortLocker`, **Name:** `Escort gear`
   - Inventory ถ้ามีของ ให้คลิกขวาลบออกให้ว่าง
   - ช่อง Scripts **ไม่ต้องใส่อะไร**
5. **OK** (ถ้าถามสร้าง object ใหม่ ตอบ **No**)

### F2. เมนูคุ้มกัน (Message)
1. **Miscellaneous → Message** → คลิกขวา → **New**
2. **ID:** `DPLC_ConvoyEscortMenu`, ติ๊ก **Message Box**, **Owner Quest:** `DPLC_Controller`
   (Title ปล่อยว่าง)
3. **Message Text** (5 บรรทัด):
   ```
   Minutemen: %.0f (%.0f available)
   Synths: %.0f (%.0f available)
   Settlers: %.0f. Next settler: level %.0f, gear %.0f
   Escort power: %.0f
   Morale: %.0f
   ```
4. **Menu Buttons** 8 ปุ่ม ตามลำดับ: `Add Minuteman`, `Remove Minuteman`, `Add synth`,
   `Remove synth`, `Next settler`, `Take this settler`, `Clear settlers`, `Back`
5. **OK**

### F3. แก้เมนูกล่องเดิม `DPLC_ConvoyCrateMenu`
1. ดับเบิลคลิก **DPLC_ConvoyCrateMenu**
2. **Message Text** เพิ่มบรรทัดที่ 3:
   ```
   C.H.A.S.E. supply crate.
   Destination: <Alias=DestChosen>
   Escort power: %.0f. Morale: %.0f
   ```
3. **Menu Buttons** ต้องเป็น 6 ปุ่มตามลำดับนี้ (แก้ข้อความปุ่มเดิมที่ Item Text แล้วเพิ่มใหม่ 2 ปุ่ม):
   `Dispatch convoy`, `Change destination`, `Escort`, `Escort gear`, `Open crate`, `Cancel`
4. **OK**

### F4. ผูกกับกล่อง
1. **WorldObjects → Container → DPLC_ConvoyCrate** → Scripts → `DPLC:ConvoyCrate` →
   **Properties** → **Auto-Fill All**
   (`DPLC_ConvoyEscortMenu` และ `DPLC_EscortLocker` ต้องมีค่า)
2. **OK** → **OK** → **File → Save** → ปิด CK แล้วบอก Claude

## G. เควสต์ Liberate สำหรับนิคมที่ถูกยึด (Phase 2)

ทำให้นิคมที่ถูกยึดขึ้นเป็นเป้าหมายเควสต์ใน Pip-Boy พร้อมหมุดบนแผนที่และเข็มทิศ
(การเปลี่ยนชื่อหมุดเป็น `<ชื่อ> - OCCUPIED` ทำใน DLL ไม่ต้องใช้ CK)

⚠️ เปิด CK แบบ **B0** เท่านั้น (ห้ามทำ A0-A4)

### G1. ช่องรายการนิคมที่ถูกยึด (Ref Collection Alias)
1. ดับเบิลคลิก quest **DPLC_Controller** → แท็บ **Quest Aliases**
2. คลิกขวาในตาราง → **New Ref Collection Alias**
3. **Alias Name:** `OccupiedWorkshops`
4. ติ๊ก **Optional** และ **Allow Reserved**, ช่องเติมค่า (Fill Type) ปล่อยว่าง → **OK**
5. ตารางควรมี 13 แถว: แถวสุดท้ายคือ `OccupiedWorkshops` (ID 12) → ถ่ายรูปตารางส่งมา

### G2. เป้าหมายเควสต์ 20
1. แท็บ **Quest Objectives** → คลิกขวา → **New**
2. **Objective Index:** `20`
3. **Display Text:** `Liberate occupied settlements` (ข้อความชั่วคราว นักเขียนแก้ทีหลังได้)
4. ช่อง **Quest Targets** คลิกขวา → **New** → **Target Alias:** `OccupiedWorkshops`
5. **OK** → **OK**
6. **File → Save** แล้วปิด CK แล้วบอก Claude (จะเปลี่ยน QUEST_VERSION เป็น 4 ให้ quest รับช่องใหม่)
