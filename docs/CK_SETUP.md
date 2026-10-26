# Creation Kit setup, step by step (TESTING.md Level 3)

คู่มือนี้เขียนเป็นภาษาไทยสำหรับเจ้าของโปรเจกต์ ส่วนชื่อปุ่ม เมนู และ ID
ใน Creation Kit (CK) จะคงเป็นภาษาอังกฤษตามที่เห็นบนหน้าจอ

ทำทีละส่วน ทดสอบในเกมให้ผ่านก่อน แล้วค่อยไปส่วนถัดไป:

- **ส่วน A: quest `DPLC_Controller`** (เอกสารนี้) ทำให้ระบบทำงานเองโดยไม่ต้องพิมพ์ Tick
  และมี SOS พร้อมจุดหมายบนแผนที่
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

## A1. Holding cell และ marker ของ SOS

marker นี้จะถูก script ย้ายไปที่จุดซุ่มโจมตีตอนเกิด SOS

1. หาหน้าต่าง **Cell View** (ปกติอยู่มุมซ้ายล่าง)
2. ช่อง **World Space** ด้านบน เลือก **Interiors**
3. คลิกขวาที่รายการ cell ด้านล่าง → **New**
   - ถ้าไม่มีเมนู New ให้ใช้เมนู **World → Cells...** แล้วกดปุ่ม **New** แทน
4. ในหน้าต่าง cell ใหม่:
   - **ID:** `DPLCHoldingCell`
   - **Name:** เว้นว่าง
   - กด **OK**
5. ใน Cell View ดับเบิลคลิก **DPLCHoldingCell** ช่อง Render Window จะว่างหรือดำ เป็นเรื่องปกติ
6. หาหน้าต่าง **Object Window** → ต้นไม้ด้านซ้าย **WorldObjects → Static**
7. ช่อง **Filter** พิมพ์ `XMarkerHeading`
8. **ลาก** `XMarkerHeading` จากรายการไปปล่อยใน **Render Window**
9. ใน Cell View ฝั่งขวา (รายการ object ใน cell) ดับเบิลคลิกแถว `XMarkerHeading`
   ที่เพิ่งวาง หน้าต่าง **Reference** จะเปิดขึ้นมา
10. ตั้งค่า:
    - **Reference Editor ID:** `DPLC_SOSMarkerRef`
    - ติ๊ก **Persistent Reference**
    - กด **OK**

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
   `LvlRaider`, `LvlGunner`, `ActorTypeHuman`, `ActorTypeSuperMutant`
5. ใส่ค่าที่เหลือด้วยมือ คลิกชื่อ property แล้วเลือกค่าทางขวา:

   | Property | ค่า |
   |---|---|
   | `SOSMarker` | **Pick Reference** → Cell `DPLCHoldingCell` → Ref `DPLC_SOSMarkerRef` |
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
