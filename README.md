# Eyeris — Retail POS System

**Completed Super Store Inventory and Sales Application (Increments 1–3 — *Introduction to Software Engineering* course project)**

Eyeris is a standalone **C++17 desktop Point-of-Sale (POS) and inventory management system** powered by **Qt 6**, **QtKeychain**, **OpenCV 4/5**, and a custom, in-house **Code 128 Set B** barcode engine.

- **Increment 1** built the Code 128 Set B encoder, Mod-103 checksum, renderer, camera localizer, and decoder from scratch.
- **Increment 2** embedded that engine into a multi-page POS with a persistent product catalogue, live inventory checks, camera-driven cart management, pricing / tax / discount calculation, billing, on-hold orders, and an order history archive.
- **Increment 3 (Final Release)** completed the system with a role-based launch flow (**Cashier** / **Manager** secured by a 4-digit OS credential-store PIN via `Qt6Keychain`), product categories with prefix-based barcode allocation and permanent issued-barcode tracking, stock reservations for held orders with live repricing on resume, tiered product / seasonal / special discounts with post-discount percentage tax and whole-PKR rounding, Manager-approved paid-bill edits and complete refunds within 168 hours, automated A4 PDF bill generation and staged archive cleanup, an 8-report Manager analytics suite, and atomic, crash-recoverable 8-file persistence.

The Code 128 encoder, checksum, and decoder are **written by the team from scratch**. No external barcode library (such as ZXing or OpenCV's `BarcodeDetector`) is used. Qt provides the graphical interface, PDF rendering, and OS credential-store integration (`Qt6Keychain`); OpenCV provides image processing, computer-vision localization, and camera streaming.

---

## Table of Contents

1. [Features](#features)
2. [Requirements Covered](#requirements-covered)
3. [Tech Stack](#tech-stack)
4. [Building and Running](#building-and-running)
5. [Using the Application](#using-the-application)
6. [Architecture & System Flow](#architecture--system-flow)
7. [Data Storage & File Formats](#data-storage--file-formats)
8. [Repository Structure](#repository-structure)
9. [UML Diagrams & Module Reference](#uml-diagrams--module-reference)
10. [Error Handling](#error-handling)
11. [Design Decisions](#design-decisions)
12. [Team](#team)
13. [Documentation](#documentation)

---

## Features

### Launch Screen, Roles, and Manager PIN Security

- **Role-based startup:** launching Eyeris opens a branded **Cashier** / **Manager** role picker. Clicking **Switch Role** in the sidebar stops the camera, clears active selections, locks the session, and returns to the launch screen.
- **Cashier access:** enters immediately with no PIN and sees **Current Order** and **Order History**. Only Cashiers can create/hold orders, resume held orders, or discard resumed drafts.
- **Manager access:** requires a 4-digit PIN (`0000`–`9999`, leading zeros preserved) stored securely in the OS credential store via **`Qt6Keychain`** (macOS Keychain / Windows Credential Store, `setInsecureFallback(false)` — never written to plaintext files). Includes first-time PIN setup, a **Settings** page to change the PIN, and per-action Manager PIN approval structurally bound to the exact paid-bill edit draft.

### Point of Sale and Checkout (Current Order — Cashier)

- **Continuous camera scanning:** the live webcam preview starts automatically when opening **Current Order** (`PosScanner`, 200 ms polling, audio beep on accepted scan). Repeated frames of the same barcode are deduplicated; the scanner re-arms only after **4 uninterrupted absent polls and 800 ms**.
- **Scan to cart:** each accepted scan adds `1` Count item or `1.000 kg` Weight to its cart row. If the default quantity exceeds available stock while stock is still greater than zero, the product opens as a pending row prompting the cashier to enter a valid quantity.
- **Inline quantities:** each row uses a `QuantityStepper` (`−`, editable numeric field, `+`; step `1` for Count, `0.5 kg` for Weight). `Enter` commits the replacement total, `Escape` cancels the draft, and `0` removes the row.
- **Live stock and reservation checks:** enforces `(existing + requested) <= (onHand - reserved)` against live storage, excluding a resumed held order's own reservation.
- **Two billing actions:**
  - **Generate Bill (`Paid`):** validates payment (`Cash` allows `amountReceived >= payable` and computes change; `Card` and `Wallet` require exact `payable`), deducts `onHand` stock, assigns an 8-digit Order ID (`<6-digit seq><DD>`) and a 9-digit Bill ID, persists atomically, auto-generates `data/bills/<billId>.pdf`, and opens **Order History** on the new bill.
  - **Put on Hold (`OnHold`):** saves the order with no recorded payment and **reserves the saved quantities** without decrementing `onHand`. Resume from the **Held Orders** dropdown (when **Current Order** has no active cart or draft) or via **Resume Order** in **Order History**; resumed orders **reprice live** from the current catalogue and active promotions, and **Discard Resumed Draft** cancels the resume.

### Pricing, Discounts, Tax, and Whole-PKR Rounding

- **Exact integer arithmetic in memory:** money is `int64_t` paisas (`100 paisa = PKR 1.00`), quantities are `int64_t` thousandths (`1000 = 1 item / 1.000 kg`), and rates are `int32_t` basis points (`100 bps = 1.00%`). Intermediate multiplications use 128-bit integers with half-up rounding.
- **Three discount tiers:**
  - **Product discount:** fixed PKR discount per item or kg.
  - **Seasonal discount:** automatic percentage (`0%–100%`) active within inclusive start/end dates (**at most one enabled season at a time**).
  - **Special discount:** automatic percentage capped at **`8%` (`800 bps`)**.
  - The combined seasonal + special percentage is applied once to `(subtotal - productDiscount)` (capped at `100%`, trimming special first), split proportionally (1-paisa ties go to seasonal), and allocated proportionally across lines.
- **Post-discount percentage tax:** per-product tax rate (`0%–100%`) is applied to each line's net amount *after* both product and order-level discounts (per FBR guidance).
- **Whole-PKR payable rounding:** the final bill payable is rounded to the nearest whole PKR (`.50` rounds up, `< .50` rounds down), and the signed `roundingAdjustment` is persisted and shown on the bill and PDF.

### Order History, Paid-Bill Modifications, Refunds, Bill PDFs, and Archives

- **Shared inspector (Cashier & Manager):** **Order History** provides **History** and **Archives** tabs displaying saved bills with historical prices, tax rates, discounts, quantities, payment records, status badges (`On hold`, `Paid`, `Modified`, `Complete Refund`, `Archived`), and adjustment audit logs.
- **Resume Order (Cashier-only):** replaces the earlier direct settlement button; restores any active `OnHold` order into **Current Order** for live repricing, edits, and payment.
- **Edit Paid Quantities (`Modified` / `Complete Refund`):** available on non-archived `Paid` bills (not already completely refunded) within **168 elapsed hours (7 days)** of original payment. Previews live payable differences using the bill's historical unit prices, tax percentages, and applied promotional rates. Quantity reductions expose sellable `Restock quantity` inputs (`0..reduction`); increases check live available stock; setting all lines to `0` triggers a **Complete Refund**. Committing requires a 4-digit Manager PIN approval bound (`ManagerApproval`) to the exact `PaidEditDraft`, records a `BillAdjustment` revision, updates inventory, and replaces the bill PDF.
- **A4 Bill PDFs (`BillPdfService`):** generated via `QPdfWriter`, `QTextDocument`, and `QSaveFile` to `data/bills/<billId>.pdf` (local file paths are omitted from the printed document). Supports **Open Bill PDF** (`QDesktopServices`) and **Generate Bill PDF** (retry on failure or regenerate after unarchiving).
- **Archive & Unarchive:** hides orders in **Archives** while preserving financial history. Archiving a `Paid` bill removes its PDF safely via two-phase staging (`.pdf.archiving`). Unarchiving an `OnHold` order checks whether all saved quantities can be re-reserved and lists shortages if restock is required.

### Products, Categories, and Discounts Management (Manager)

- **Products & Discounts** groups catalogue management into three tabs: **Products**, **Categories**, and **Discounts**.
- **Categories:** create, edit, and delete product categories with 2-digit IDs (`10`–`99`), names, and acronyms. Category IDs serve as barcode prefixes; deletion is blocked if any product belongs to the category or any barcode was ever issued under its prefix.
- **Prefix-based barcode allocation:** new product barcodes are automatically assigned as `<2-digit categoryId><lowest never-issued 0001..9999 suffix>`, saved as PNGs under `data/barcodes/`, and permanently recorded in `PosMeta.txt` (`issued`). Reclassifying a product retires the old barcode and issues a new one while preserving `productId`. **Generate Barcode Preview** renders the next candidate label without committing it.
- **Inventory & integrity guards:** displays `On hand`, `Reserved`, and `Available` counts with **Out of stock** and **Fully reserved** badges; blocks reducing `onHand` below reserved holds; blocks deleting products or changing their unit while referenced by active `OnHold` orders; detects concurrent product edits via optimistic snapshot matching.
- **Discounts:** create and edit saved seasons (enforcing at most one active season) and configure the Special Discount (`0%–8%`).

### Manager Analytics & Reports

- **8 tabular report types:** `Incomplete Orders`, `Completed Orders`, `Cash Sales`, `All Sales`, `Payment Mix`, `Top Ten Sold`, `Highest Remaining Stock`, and `Lowest Remaining Stock`.
- **Flexible filters:** `Day`, `Week` (Monday–Sunday), `Month`, `Year`, `All time`, and `Custom dates` (period controls adapt to the selected report); payment-method checkboxes (`Cash`, `Card`, `Wallet`) for `All Sales` and `Completed Orders`; measurement-unit filter (`Count and Weight`, `Count`, `Weight`) for top-sold and stock reports.
- **Actionable KPIs:** sales reports show **Collected**, **Total discounts**, **Refunds**, and **Net collections**; `Incomplete Orders` totals unpaid holds and per-line reservations; stock reports count out-of-stock products; `Payment Mix` uses largest-remainder 2-decimal percentages summing to `100.00%`; `Top Ten Sold` and stock rankings separate Count and Weight items. Archived orders are excluded from all reports.

### Reused Increment 1 Barcode Engine

- The team-written Increment 1 Code 128 Set B encoder (`barcodeGenerator`), renderer (`BarcodePlotter`), PNG saver (`BarcodeImageIO`), camera localizer (`camera-harness`), and decoder (`BarcodeDecoder`) are actively compiled and reused directly by `BarcodeAssetService` (product label previews and PNGs) and `PosScanner` (continuous checkout scanning).
- The legacy standalone Increment 1 GUI pages (`Home`, `Generate`, `Upload`, `Camera`) are no longer launched; Eyeris always opens the unified POS application (`PosWindow`).

---

## Requirements Covered

| Requirement | Where it is implemented | Primary actor |
|---|---|---|
| Generate a 6-digit Code 128 Set B barcode (`100000`–`999999`) | `src/barcode/barcodeGenerator.cpp`, `src/barcode/BarcodePlotter.cpp` | Manager |
| Preview barcode on screen and save as PNG | `src/barcode/BarcodeAssetService.cpp`, `src/barcode/BarcodeImageIO.cpp` | Manager |
| Read a 6-digit barcode from webcam frames with no external barcode library | `src/barcode/BarcodeDecoder.cpp`, `src/barcode/camera-harness.cpp` | Cashier |
| Continuous deduplicated camera scanning inside checkout | `src/barcode/PosScanner.cpp`, `src/ui/PosWindow.cpp` | Cashier |
| Role-based launch & 4-digit Manager PIN via OS credential store | `src/app/ManagerPinService.cpp`, `src/ui/PosWindow.cpp` | Cashier, Manager |
| Product categories (`10`–`99`) & prefix-based auto-allocated barcodes with permanent issued registry | `src/pos/ProductService.cpp`, `src/barcode/BarcodeAssetService.cpp`, `src/storage/PosStorage.cpp` | Manager |
| Reserved inventory for `OnHold` orders & live repricing on `Resume Order` | `src/pos/ProductService.cpp`, `src/pos/CartService.cpp`, `src/pos/CheckoutService.cpp` | Cashier |
| Three-tier discounts (product, seasonal, special <= 8%), post-discount % tax, whole-PKR rounding | `src/pos/DiscountService.cpp`, `src/pos/PricingCalculator.cpp`, `src/ui/ManagerCataloguePage.cpp` | Manager, Cashier |
| Record orders, order details, bills, bill details, and adjustments atomically across 8 files | `src/storage/PosStorage.cpp`, `src/storage/IdGenerator.cpp`, `src/pos/CheckoutService.cpp` | Cashier, Storage |
| Legacy Increment 2 catalogue import (`--import-increment2-catalogue`) | `src/storage/PosStorage.cpp`, `src/app/main.cpp` | Storage |
| Manager-approved paid-bill edits & complete refunds within 168 hours with restock control | `src/pos/CheckoutService.cpp`, `src/app/ManagerPinService.cpp`, `src/ui/PosWindow.cpp` | Cashier, Manager |
| Automatic A4 Bill PDF generation, regeneration, and staged archive deletion | `src/pos/BillPdfService.cpp`, `src/pos/HistoryService.cpp` | Cashier, Manager |
| 8-report Manager analytics suite with date, payment, and unit filters | `src/pos/ReportService.cpp`, `src/ui/ReportsPage.cpp` | Manager |

---

## Tech Stack

| Area | Technology / version | Role in the project |
|---|---|---|
| **Language** | C++17 | Language standard used across all modules |
| **GUI & PDF framework** | Qt 6 (`Widgets`, `Svg`, `Gui` — `QPdfWriter`, `QSaveFile`) | Desktop UI, navigation, SVG icons, and atomic A4 PDF generation |
| **Credential store** | `Qt6Keychain` (`0.18.0`, auto-fetched via CMake `FetchContent` if not installed) | Stores the 4-digit Manager PIN in macOS Keychain / Windows Credential Store |
| **Computer vision** | OpenCV 4 (`core`, `imgproc`, `imgcodecs`, `videoio`, `objdetect`) — OpenCV 5 also supported (`+ geometry`) | Webcam capture, thresholding, perspective warp, barcode rendering |
| **Build system** | CMake 3.16 or newer | Cross-platform build management |
| **Compilers** | MSVC 2022 (v143+), Apple Clang 14+, GCC 10+ | Supported toolchains |

---

## Building and Running

### Prerequisites

- A C++17 compiler (MSVC 2022, Apple Clang 14+, or GCC 10+)
- **CMake** 3.16 or newer
- **Qt 6** with the `Widgets` and `Svg` modules
- **OpenCV 4** (or OpenCV 5) with CMake config files installed
- **Qt6Keychain** (optional to pre-install — CMake automatically fetches `v0.18.0` via `FetchContent` if not found locally, which requires network access on the first configure)
- A webcam, for live barcode scanning

### Windows (Visual Studio 2022 + MSVC)

Adjust the paths to match your machine.

```powershell
# 1. Configure CMake with the Qt 6 and OpenCV 4 paths:
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="D:/Qt/6.11.0/msvc2022_64" `
  -DOpenCV_DIR="D:/opencv/build"

# 2. Compile in Release mode:
cmake --build build --config Release --parallel 4

# 3. Deploy the Qt runtime DLLs and plugins (first time only):
& "D:\Qt\6.11.0\msvc2022_64\bin\windeployqt.exe" --release "build\Release\Eyeris.exe"

# 4. Copy the OpenCV DLL (if it is not already on your PATH):
Copy-Item "D:\opencv\build\x64\vc16\bin\opencv_world4140.dll" "build\Release\" -Force

# 5. Launch Eyeris:
.\build\Release\Eyeris.exe
```

### macOS (Clang + Homebrew)

```sh
# 1. Configure:
cmake -S . -B build/eyeris-ui \
  -DCMAKE_PREFIX_PATH="$HOME/Qt/6.11.0/macos" \
  -DOpenCV_DIR=/opt/homebrew/opt/opencv@4/lib/cmake/opencv4

# 2. Build:
cmake --build build/eyeris-ui --parallel 4

# 3. Run:
./build/eyeris-ui/Eyeris.app/Contents/MacOS/Eyeris
```

- `CMAKE_PREFIX_PATH` should point to your Qt 6 kit (the folder containing `lib/cmake/Qt6`).
- `OpenCV_DIR` should point to the folder containing `OpenCVConfig.cmake`.
- On macOS the build produces an app bundle, and the system requests webcam and Keychain permissions when first accessed.

### Linux and other setups

The same CMake project applies. Point `CMAKE_PREFIX_PATH` at your Qt 6 kit and `OpenCV_DIR` at the folder containing `OpenCVConfig.cmake`, then build and run the `Eyeris` executable from the build directory.

> **Runtime assets and data:** CMake automatically copies `assets/` into the build output (`<exe-dir>/assets`, or `Eyeris.app/Contents/Resources/assets` on macOS). POS records are stored in the project's git-ignored `data/` folder (`EYERIS_PROJECT_DATA_DIR`), guarded by a single-instance lock (`data/.eyeris.lock`).

### Importing an Increment 2 Catalogue

Eyeris detects legacy Increment 2 `data/` folders at startup and refuses to mix or overwrite formats. To migrate an existing Increment 2 product catalogue into a fresh, empty Increment 3 `data/` directory:

```powershell
.\build\Release\Eyeris.exe --import-increment2-catalogue "<path-to-increment2-data-dir>"
```

The importer validates legacy products and barcode PNGs, creates placeholder categories (`Category <prefix>` / `CAT<prefix>`), converts Increment 2 per-unit tax amounts into percentage basis points, copies the PNG assets, and registers all imported barcodes in `PosMeta.txt`.

---

## Using the Application

Launching Eyeris displays the **Launch Screen** with two role buttons:

- **Cashier:** enters directly into **Current Order** with access to **Current Order** and **Order History**.
- **Manager:** on first use, sets a 4-digit Manager PIN (`Set Manager PIN`); on subsequent launches, enters the PIN to unlock **Products & Discounts**, **Reports**, **Order History**, and **Settings**.

Click **Switch Role** at the bottom of the sidebar at any time to lock the session and return to the launch screen.

```text
+-----------------------+------------------------------------+------------------------------------+
| SIDEBAR               | CENTRE PANEL (List / Controls)     | RIGHT PANEL (Inspector / Details)  |
|                       |                                    |                                    |
| [1] Current Order     | Cart items, inline qty (+/-),      | Live Camera Feed, Scanned Product  |
|     (Cashier)         | Held Orders, Customer, Payment     | details, stock, tax, discount      |
|                       |                                    |                                    |
| [2] Order History     | [History] [Archives] tabs          | Saved bill, PDF actions, Resume    |
|     (Cashier/Manager) | Order list & status badges         | (Cashier), Edit Paid Quantities    |
|                       |                                    |                                    |
| [3] Products &        | [Products] [Categories] [Discounts]| Selected product/category editor,  |
|     Discounts (Mgr)   | Lists & Add buttons                | barcode preview, season/special    |
|                       |                                    |                                    |
| [4] Reports (Mgr)     | Report type, Period, Custom dates, | KPI tiles & tabular report output  |
|                       | Payment modes, Unit filter         | (Sales, Mix, Top 10, Stock)        |
|                       |                                    |                                    |
| [5] Settings (Mgr)    | Change 4-digit Manager PIN card (Current PIN, New PIN, Confirm new PIN)   |
| [Switch Role]         | Locks session & returns to Launch Screen                                |
+-----------------------+------------------------------------+------------------------------------+
```

### Page 1: Current Order (Cashier)

1. **Scan.** The camera starts automatically. A scan adds `1` Count item or `1.000 kg` Weight (with an audio beep) and displays the product's full specifications and live availability on the right. If the default exceeds available stock (while stock > 0), the row opens as pending so you can enter a valid quantity.
2. **Adjust quantity.** Type a replacement total in the row's quantity box and press `Enter` (`Escape` cancels; `0` removes the row), or click `+` / `−` (`1` for Count, `0.5 kg` for Weight).
3. **Bill or Hold.**
   - **Generate Bill (`Paid`):** enter Customer Name (required), optional Contact, Payment Amount (auto-filled until edited; exact total required for `Card`/`Wallet`), Payment Mode (`Cash`, `Card`, `Wallet`), and optional Merchant. Click **Generate Bill** to save, generate the PDF, and open **Order History** on the new bill.
   - **Put on Hold (`OnHold`):** enter Customer Name and click **Put on Hold**. Stock is reserved (not deducted), no payment is recorded, and checkout stays on **Current Order**.
4. **Resume.** With an empty cart and no uncommitted draft, pick an order from **Held Orders** (or click **Resume Order** in **Order History**). The order reprices live against the current catalogue and active promotions; click **Discard Resumed Draft** to cancel without altering the hold.

### Page 2: Order History (Cashier & Manager)

1. **Inspect.** Switch between **History** and **Archives** tabs. Select an order to inspect its saved bill, line-level tax and discounts, totals, rounding adjustment, payment record, and any post-payment adjustment log.
2. **Bill PDF.** For non-archived `Paid` bills without recovery warnings, click **Open Bill PDF** to view the saved A4 receipt, or **Generate Bill PDF** if a PDF needs to be created/regenerated.
3. **Resume Order (Cashier-only).** Select an active `OnHold` order and click **Resume Order** to bring it back into **Current Order** for live repricing and payment.
4. **Edit Paid Quantities (`Modified` / `Complete Refund`).** Eligible non-archived `Paid` bills within **168 hours** of original payment show **Edit Paid Quantities**. Adjust line quantities (setting all to `0` issues a **Complete Refund**) and choose sellable `Restock quantity` for any reductions. A live preview shows the refund or additional amount due. Enter a 4-digit Manager PIN, click **Approve**, and then **Confirm Settlement**.
5. **Archive / Unarchive.** Click **Archive Order** to move an order to **Archives** (deleting a paid bill's PDF safely via staging). **Unarchive Order** restores it; for `OnHold` orders, Eyeris verifies that stock can be re-reserved first.

### Page 3: Products & Discounts (Manager)

- **Products tab:** browse items with live `Available` stock, unit price, and **Out of stock** / **Fully reserved** badges. Select an item to inspect `On hand`, `Reserved`, and `Available`, edit price/tax %/discount/category, delete (if unreferenced by active holds), or click **Add Product** and **Generate Barcode Preview** to create a new item with an auto-allocated category-prefix barcode.
- **Categories tab:** create, edit, or delete categories (`10`–`99` ID prefixes). Deletion is blocked if products belong to the category or barcodes were ever issued under its prefix.
- **Discounts tab:** manage **Saved seasons** (edit dates, percentage, and enabled state — at most one active season at a time), use **Create a season**, and configure the **Special discount** (`0%–8%`).

### Page 4: Reports (Manager)

1. Pick a **Report type** (`Incomplete Orders`, `Completed Orders`, `Cash Sales`, `All Sales`, `Payment Mix`, `Top Ten Sold`, `Highest Remaining Stock`, `Lowest Remaining Stock`).
2. Adjust the dynamic filters shown for that report: **Period** (`Day`, `Week`, `Month`, `Year`, `All time`, `Custom dates` with `From`/`To` pickers), **Payment methods** (`Cash`, `Card`, `Wallet`), or **Measurement unit** (`Count and Weight`, `Count`, `Weight`).
3. Click **Generate Report** to populate the KPI summary tiles and results table.

### Page 5: Settings (Manager)

Use the **Change PIN** card to update the 4-digit Manager PIN (`Current PIN`, `New PIN`, `Confirm new PIN`, **Save PIN**). The updated PIN applies immediately to Manager login and paid-bill edit approvals.

**Tips for a good scan:** keep the whole barcode in view including the white margins on each side, use even lighting without glare, show only one barcode at a time, and hold it steady and large enough in the frame.

---

## Architecture & System Flow

Services are composed by non-owning reference dependency injection in `src/app/main.cpp`. The Qt UI layer (`PosWindow`, `ManagerCataloguePage`, `ReportsPage`) sits on top and coordinates user workflows across the domain, storage, PDF, barcode, and credential-store services.

```mermaid
flowchart TD
    UI["PosWindow / ManagerCataloguePage /<br/>ReportsPage / main.cpp<br/>Qt 6 UI layer"]
    PIN["ManagerPinService<br/>Qt6Keychain OS credential store"]

    subgraph FRONT["Cashier, history & PDF services"]
        SCAN["PosScanner<br/>continuous camera scan"]
        CART["CartService<br/>working cart & resumed hold"]
        CHK["CheckoutService<br/>quote, bill, hold, paid edits"]
        HIST["HistoryService<br/>list, archive, PDF recovery"]
        PDF["BillPdfService<br/>A4 QPdfWriter + QSaveFile"]
    end

    subgraph CORE["Domain & analytics services"]
        PROD["ProductService<br/>categories, catalogue, reservations"]
        DISC["DiscountService<br/>seasons & special discount"]
        PRICE["PricingCalculator<br/>128-bit integer math"]
        REP["ReportService<br/>8 analytical reports"]
        IDS["IdGenerator<br/>product, order, bill IDs"]
        ASSET["BarcodeAssetService<br/>barcode PNG assets"]
    end

    subgraph STORE["Storage"]
        IPOS["IPosStore (interface)"]
        POS["PosStorage<br/>8 .txt files + atomic staging"]
    end

    subgraph INC1["Reused Increment 1"]
        SRC["ImageSource<br/>camera, locate, straighten"]
        DEC["BarcodeDecoder<br/>Code 128 Set B"]
        GEN["barcodeGenerator, BarcodePlotter,<br/>BarcodeImageIO"]
    end

    UI --> SCAN
    UI --> CART
    UI --> CHK
    UI --> HIST
    UI --> PROD
    UI --> DISC
    UI --> REP
    UI --> PIN

    SCAN --> SRC
    SCAN --> DEC
    CART --> PROD
    CHK --> IPOS
    CHK --> PROD
    CHK --> PRICE
    CHK --> DISC
    CHK --> IDS
    CHK --> HIST
    HIST --> IPOS
    HIST --> PROD
    HIST --> PDF
    REP --> IPOS
    REP --> PROD
    PROD --> IPOS
    PROD --> ASSET
    PROD --> IDS
    DISC --> IPOS
    ASSET --> GEN
    POS -.implements.-> IPOS
```

### Scan-to-cart flow

```mermaid
flowchart LR
    CAM["Webcam frame"] -->|"ImageSource::nextFrame"| LOC["Locate and straighten barcode"]
    LOC --> DEC["BarcodeDecoder::decode"]
    DEC --> CHG{"New presentation?<br/>(4 absent polls & 800 ms)"}
    CHG -->|"No"| KEEP["Keep current cart row"]
    CHG -->|"Yes"| LOOK["ProductService::findByBarcode"]
    LOOK -->|"Not found"| NF["Product not found in catalogue"]
    LOOK -->|"Found"| STK{"available = onHand - reserved<br/>(excl. resumed hold)"}
    STK -->|"Default fits"| ROW["Add 1 item / 1.000 kg & play beep"]
    STK -->|"Default exceeds available > 0"| PEND["Open pending quantity prompt"]
    STK -->|"Zero available"| WARN["Show stock deficit error"]
    ROW --> QT["CheckoutService::quote<br/>(PricingCalculator + DiscountService)"]
```

### Generate Bill (Paid)

```mermaid
sequenceDiagram
    actor C as Cashier
    participant UI as PosWindow
    participant CK as CheckoutService
    participant DS as DiscountService
    participant PS as ProductService
    participant PC as PricingCalculator
    participant ID as IdGenerator
    participant ST as IPosStore
    participant HS as HistoryService / BillPdfService

    C->>UI: Enter customer & payment, click Generate Bill
    UI->>CK: generateBill(items, customer, payment, Paid, timestamp)
    CK->>DS: termsFor(timestamp)
    CK->>PS: Validate products, units & available stock
    CK->>PC: calculate(lines, terms)
    CK->>ID: saleIds(data, timestamp)
    CK->>PS: deductStock(products, lines)
    CK->>ST: save(data) (atomic staging)
    CK->>HS: generate A4 PDF (data/bills/<billId>.pdf)
    CK-->>UI: Result of SaleRecord
    UI-->>C: Cart cleared, Order History opens on new bill
```

### Edit Paid Bill / Complete Refund

```mermaid
sequenceDiagram
    actor U as Cashier / Manager
    participant UI as PosWindow
    participant CK as CheckoutService
    participant PIN as ManagerPinService
    participant ST as IPosStore
    participant PDF as BillPdfService

    U->>UI: Edit quantities & restock counts
    UI->>CK: previewPaidEdit(billId, lines, now)
    CK-->>UI: Check 168h window & preview refund/delta
    U->>UI: Manager enters 4-digit PIN, clicks Approve
    UI->>PIN: approvePaidEdit(pin, draft)
    PIN-->>UI: ManagerApproval (bound to exact draft)
    U->>UI: Click Confirm Settlement
    UI->>CK: applyPaidEdit(draft, approval, now)
    CK->>CK: Verify draft match, revision & 168h cutoff
    CK->>ST: Apply stock diff, append BillAdjustment, save()
    CK->>PDF: Regenerate data/bills/<billId>.pdf
    CK-->>UI: Updated SaleRecord (Modified / Complete Refund)
```

---

## Data Storage & File Formats

Eyeris stores all operational data in the project's git-ignored `data/` folder:

- **8 UTF-8 plain-text record files:** `PCategory.txt`, `Product.txt`, `Order.txt`, `OrderDetail.txt`, `Bill.txt`, `BillDetail.txt`, `Seasons.txt`, `PosMeta.txt`
- **Generated barcode PNGs:** `data/barcodes/<6-digit-barcode>.png` (referenced relative to `data/` as `"barcodes/<barcode>.png"`)
- **Generated A4 bill PDFs:** `data/bills/<9-digit-billId>.pdf` (referenced relative to `data/` as `"bills/<billId>.pdf"`; archive deletions stage through `.pdf.archiving`)
- **Single-instance lock & atomic staging:** `data/.eyeris.lock` prevents concurrent launches. Saves write through staged directories (`before/`, `after/`, `prepared`, `committed`, `.absent`) with automatic crash recovery or rollback on startup load.
- **Manager PIN:** stored in the OS credential store via `Qt6Keychain` (service `"Eyeris"`, key `"manager-pin"`) — **never** stored under `data/`.

**Units (In-memory vs On-disk):**
- **In-memory (`src/pos/PosTypes.h`):** money is `int64_t` **paisas** (`100 = PKR 1.00`), quantities are `int64_t` **thousandths** (`1000 = 1 item / 1.000 kg`), rates are `int32_t` **basis points** (`100 = 1.00%`).
- **On-disk (`src/storage/PosStorage.cpp`):** strings use C++ `std::quoted` (single-line double-quoted), booleans are unquoted `true`/`false`, absent optional scalars are `-`, money and percentages use **2 decimal places** (`450.00`, `17.00`), `Count` quantities are **whole integers** (`5`), and `Weight` quantities use **3 decimal places** (`2.500`).

### 1. `PCategory.txt` (`#`-terminated)

```text
"<categoryId>" "<name>" "<acronym>" #
```

```text
"10" "Beverages" "BEV" #
```

### 2. `Product.txt` (`#`-terminated)

```text
"<id>" "<barcode>" "<categoryId>" "<acronym>" "<name>" <unit> <unitPrice> <taxRate%> <discountPerUnit> <onHand> "<barcodeImagePath>" #
```

```text
"1" "100001" "10" "BLKTEA" "Black Tea" weight 150.00 17.00 5.00 100.000 "barcodes/100001.png" #
```

### 3. `Order.txt` (`#`-terminated)

Stores the **original/first** payment tender values; subsequent paid-edit adjustments live in `PosMeta.txt`.

```text
"<orderId>" "<createdDate>" "<createdTime>" <epochSeconds> "<customerName>" "<customerContact>" <orderStatus> <archived> <paymentMode|-> "<merchant>" <firstAmountReceived> <firstChangeReturned> #
```

```text
"00000426" "2026-11-26" "10:59:25" 1795690765 "Zeeshan" "03001234567" paid false cash "" 1100.00 25.00 #
```

### 4. `OrderDetail.txt` (no `#`)

```text
"<orderId>" "<productId>" "<barcode>" <quantity>
```

```text
"00000426" "1" "100001" 1.000
```

### 5. `Bill.txt` (no `#`)

`totalAmountReceived` reflects the initial tender plus all positive adjustment deltas.

```text
"<billId>" "<customerName>" "<orderId>" <subtotal> <tax> <productDiscount> <payable> <totalAmountReceived> <changeReturned> <billStatus> <seasonalDiscount> <specialDiscount> "<billDate>" "<billTime>"
```

```text
"000000004" "Zeeshan" "00000426" 150.00 24.65 5.00 170.00 170.00 0.00 paid 0.00 0.00 "2026-11-26" "10:59:25"
```

### 6. `BillDetail.txt` (no `#`)

```text
"<billId>" "<acronym>" <unitPrice> <quantity> <lineProductDiscount>
```

```text
"000000004" "BLKTEA" 150.00 1.000 5.00
```

### 7. `Seasons.txt` (`#`-terminated)

```text
"<startDate>" "<endDate>" <rate%> <active> #
```

```text
"2026-11-01" "2026-11-30" 10.00 true #
```

### 8. `PosMeta.txt` (tagged `#`-terminated records)

Stores schema version, special discount settings, permanently issued barcodes, bill metadata/PDF paths, historical line snapshots, and paid-edit adjustment revisions:

```text
format 3 #
special <rate%> <active> #
issued "<barcode>" #
bill "<billId>" <paidEpochSeconds|-> <seasonalRate%> <specialRate%> <signedRoundingAdj> <billChange> <revision> "<bills/billId.pdf>"|- #
line "<billId>" <1-based-ordinal> "<productId>" "<historicalName>" <unit> <taxRate%> <discountPerUnit> <lineTax> #
adjust "<billId>" <revision> "<date>" "<time>" <epochSeconds> <signedAmountDelta> <signedProductDiscDelta> <signedSeasonalDiscDelta> <signedSpecialDiscDelta> #
adjust-line "<billId>" <revision> "<productId>" <previousQty> <newQty> <restockQty> #
```

### Status Values

| Field | Values | Meaning |
|---|---|---|
| `OrderStatus` | `InProgress` | In-memory working checkout state (never persisted to disk) |
| | `OnHold` | Unpaid order reserving saved stock quantities |
| | `Paid` | Completed sale with stock deducted and bill PDF generated |
| `BillChange` | `Unchanged` | Paid bill as originally billed (no badge) |
| | `Modified` | Paid bill adjusted via Manager-approved edit within 168 hours |
| | `CompleteRefund` | All paid-bill quantities edited to `0` |
| `archived` | `true` / `false` | Hides order in **Archives**; deletes paid bill PDF safely |
| `Bill.txt` `billStatus` | `on-hold`, `paid`, `refunded`, `archived` | Derived status (`archived` takes precedence, then `refunded` for `CompleteRefund`) |

---

## Repository Structure

```text
ISE-Project/
├── CMakeLists.txt                              # CMake build script (Qt 6, QtKeychain, OpenCV)
├── README.md                                   # This file
├── .gitignore                                  # Ignores build/, data/, logs, and local scratch files
├── src/
│   ├── app/                                    # Application entry point & OS credential-store PIN
│   │   ├── main.cpp
│   │   ├── ManagerPinService.h
│   │   └── ManagerPinService.cpp
│   ├── ui/                                     # Qt 6 GUI pages and shared controls
│   │   ├── PosWindow.h / .cpp                  # Launch/PIN, sidebar, Current Order, History, Settings
│   │   ├── ManagerCataloguePage.h / .cpp       # Products, Categories & Discounts tabs
│   │   └── ReportsPage.h / .cpp                # 8-report Manager analytics page
│   ├── barcode/                                # Code 128 engine, camera localizer & POS scanner
│   │   ├── BarcodeAssetService.h / .cpp
│   │   ├── BarcodeDecoder.h / .cpp
│   │   ├── BarcodeImageIO.h / .cpp
│   │   ├── BarcodePlotter.h / .cpp
│   │   ├── PosScanner.h / .cpp
│   │   ├── ReaderContracts.h
│   │   ├── barcodeGenerator.h / .cpp
│   │   └── camera-harness.h / .cpp
│   ├── pos/                                    # Domain types, POS services, PDF & reporting
│   │   ├── PosTypes.h
│   │   ├── ProductService.h / .cpp
│   │   ├── CartService.h / .cpp
│   │   ├── PricingCalculator.h / .cpp
│   │   ├── DiscountService.h / .cpp
│   │   ├── CheckoutService.h / .cpp
│   │   ├── HistoryService.h / .cpp
│   │   ├── BillPdfService.h / .cpp
│   │   └── ReportService.h / .cpp
│   └── storage/                                # Storage interface, atomic persistence & IDs
│       ├── IPosStore.h
│       ├── PosStorage.h / .cpp
│       └── IdGenerator.h / .cpp
├── assets/                                     # UI branding artwork and SVG icons
│   ├── arrow-right.svg
│   ├── chevron-left.svg
│   ├── eyeris-app-background.png
│   ├── eyeris-background.png
│   ├── eyeris-brand-panel.png
│   ├── eyeris-sidebar-background.png
│   └── eyeris-wordmark.png
└── documentation/                              # Project design documents, specs & diagrams
    ├── Decisions.md                            # Architecture and design decisions register (Inc. 1–3)
    ├── Increment 1/                            # Historical Increment 1 requirements, flow & notes
    ├── Increment 2/                            # Historical Increment 2 requirements, design & notes
    └── Increment 3/
        ├── Increment3proposal.md               # Complete Increment 3 specification & architecture
        └── Diagrams/                           # Completed Eyeris use case & UML class diagrams
            ├── eyeris_usecase.png              # Complete Eyeris POS use case diagram
            ├── inc3_fig1.png                   # Fig 1: System Overview
            ├── inc3_fig2.png                   # Fig 2: Sales & Checkout Services
            ├── inc3_fig3.png                   # Fig 3: Catalogue, Reporting, Access & Storage
            ├── inc3_fig4.png                   # Fig 4: Barcode Scanning & Generation
            └── inc3_fig5.png                   # Fig 5: Catalogue & Pricing Records
```

---

## UML Diagrams & Module Reference

Click any diagram to open it full size. The Qt UI layer (`PosWindow`, `ManagerCataloguePage`, `ReportsPage`, `main.cpp`) is intentionally omitted from the backend UML class diagrams.

### Use Case Diagram

[![Use Case Diagram](documentation/Increment%203/Diagrams/eyeris_usecase.png)](documentation/Increment%203/Diagrams/eyeris_usecase.png)

### Fig 1 — System Overview

[![Fig 1 — System Overview](documentation/Increment%203/Diagrams/inc3_fig1.png)](documentation/Increment%203/Diagrams/inc3_fig1.png)

### Fig 2 — Sales & Checkout Services

[![Fig 2 — Sales & Checkout Services](documentation/Increment%203/Diagrams/inc3_fig2.png)](documentation/Increment%203/Diagrams/inc3_fig2.png)

### Fig 3 — Catalogue, Reporting, Access & Storage

[![Fig 3 — Catalogue, Reporting, Access & Storage](documentation/Increment%203/Diagrams/inc3_fig3.png)](documentation/Increment%203/Diagrams/inc3_fig3.png)

### Fig 4 — Barcode Scanning & Generation

[![Fig 4 — Barcode Scanning & Generation](documentation/Increment%203/Diagrams/inc3_fig4.png)](documentation/Increment%203/Diagrams/inc3_fig4.png)

### Fig 5 — Catalogue & Pricing Records

[![Fig 5 — Catalogue & Pricing Records](documentation/Increment%203/Diagrams/inc3_fig5.png)](documentation/Increment%203/Diagrams/inc3_fig5.png)

### Module Reference

| Module | Files | Responsibility |
|---|---|---|
| **`IPosStore` / `PosStorage`** | `src/storage/IPosStore.h`, `src/storage/PosStorage.h/.cpp` | Storage interface and atomic 8-file flat-file persistence with staging recovery and Increment 2 catalogue import. |
| **`IdGenerator`** | `src/storage/IdGenerator.h/.cpp` | Allocates monotonic `productId`, 8-digit `orderId` (`<seq><DD>`), and 9-digit `billId` values. |
| **`ManagerPinService`** | `src/app/ManagerPinService.h/.cpp` | Async 4-digit Manager PIN management via `Qt6Keychain` (`hasPin`, `initializePin`, `verifyPin`, `changePin`, `approvePaidEdit`). |
| **`ProductService`** | `src/pos/ProductService.h/.cpp` | Categories (`10`–`99`), products, prefix barcode allocation/relabeling, stock reservations, shortage checks, and optimistic update checks. |
| **`BarcodeAssetService`** | `src/barcode/BarcodeAssetService.h/.cpp` | Adapts the Increment 1 encoder/renderer to generate in-memory previews and save PNG labels under `data/barcodes/`. |
| **`DiscountService`** | `src/pos/DiscountService.h/.cpp` | CRUD for `Season` promotions (single active at a time) and `SpecialDiscount` (`<= 8%`), plus active `PricingTerms` lookup. |
| **`PricingCalculator`** | `src/pos/PricingCalculator.h/.cpp` | Pure 128-bit integer calculator for subtotals, 3-tier discounts, post-discount % tax, and whole-PKR half-up rounding. |
| **`CartService`** | `src/pos/CartService.h/.cpp` | Working cart items and optional resumed `HeldCheckout`, checking live availability excluding the resumed hold's own reservation. |
| **`PosScanner`** | `src/barcode/PosScanner.h/.cpp` | Continuous camera scanner around `ImageSource` and `BarcodeDecoder` with 4-poll / 800 ms re-arm deduplication. |
| **`CheckoutService`** | `src/pos/CheckoutService.h/.cpp` | Quotes carts, saves `Paid`/`OnHold` bills, resumes held orders, and previews/commits Manager-approved paid-bill edits and refunds. |
| **`HistoryService`** | `src/pos/HistoryService.h/.cpp` | Lists active/archived orders, manages archive/unarchive with hold-shortage checks, opens/generates bill PDFs, and runs startup PDF recovery. |
| **`BillPdfService`** | `src/pos/BillPdfService.h/.cpp` | Generates and validates A4 bill PDFs (`QPdfWriter` + `QSaveFile`) and handles two-phase `.pdf.archiving` removal staging. |
| **`ReportService`** | `src/pos/ReportService.h/.cpp` | Read-only generator for all 8 analytics reports across 6 periods with payment-mode and unit filters. |
| **`PosWindow` / `ManagerCataloguePage` / `ReportsPage`** | `src/ui/PosWindow.h/.cpp`, `src/ui/ManagerCataloguePage.h/.cpp`, `src/ui/ReportsPage.h/.cpp` | Frameless Qt 6 desktop shell, Launch/PIN flow, Current Order, Order History, Products & Discounts, Reports, and Settings pages. |
| **`ImageSource`** | `src/barcode/camera-harness.h/.cpp` | Low-level webcam stream grabber, gradient-tensor localization, and perspective warping. |
| **`BarcodeDecoder`** | `src/barcode/BarcodeDecoder.h/.cpp` | Strict Code 128 Set B decoder with Otsu binarization, multi-line sampling, and independent Mod-103 checksum verification. |
| **`barcodeGenerator`, `BarcodePlotter`, `BarcodeImageIO`** | `src/barcode/barcodeGenerator.*`, `src/barcode/BarcodePlotter.*`, `src/barcode/BarcodeImageIO.*` | Increment 1 utilities: Code 128 Set B encoding with Mod-103 checksum, `cv::Mat`/`QImage` rendering, and atomic PNG saving. |

---

## Error Handling

| Failure / scenario | System behavior |
|---|---|
| **Another Eyeris instance already running** | `data/.eyeris.lock` prevents startup and reports which data root is locked. |
| **Legacy Increment 2 store or missing Increment 3 files** | Startup refuses to load or mix formats and instructs backing up legacy data or using `--import-increment2-catalogue`. |
| **Staging directory / write failure** | Unresolved staging triggers recovery on load; failed saves roll back automatically from `before/` (or `.absent`) without corrupting data files. |
| **Camera hardware failure** | `PosScanner::poll()` returns `success = false`, stops polling, and surfaces an inline error in **Current Order**. |
| **Unregistered or held barcode** | Unknown codes display *"Product not found in catalogue."* Held barcodes are deduplicated until absent for 4 polls and 800 ms. |
| **Insufficient available stock** | Blocked with *"Insufficient stock: X already in order + Y requested exceeds Z available."* (where `available = onHand - reserved`). |
| **Reducing `onHand` below reserved holds / concurrent edit** | Blocked to protect active `OnHold` reservations; optimistic snapshot check rejects stale product updates. |
| **Category or product deletion lock** | Categories with products or issued barcodes cannot be deleted; products referenced by active `OnHold` orders cannot be deleted or change unit. |
| **Payment mismatch or stale quote** | `Card`/`Wallet` require exact `payable`; changed totals prompt re-review before completing payment. |
| **Paid-bill edit rejected** | Blocked past **168 hours** from original payment, on revision mismatch, or without a `ManagerApproval` matching the exact `PaidEditDraft`. |
| **Unarchiving an `OnHold` order without stock** | Order stays archived and lists every item requiring restock before it can be re-reserved. |
| **Bill PDF failure / recovery warning** | Paid sales remain saved even if PDF rendering fails (retryable via **Generate Bill PDF**); corrupted or conflicted staged PDFs show an amber warning and disable unsafe PDF/archive actions. |
| **Manager PIN errors** | Rejects non-4-digit PINs, incorrect PINs, overlapping PIN operations, or OS credential-store read/write failures with inline messages. |

---

## Design Decisions

| Decision | Outcome |
|---|---|
| Barcode symbology & libraries | **Code 128 Set B**, with encoder, checksum, localizer, and decoder written by the team. No external barcode library is used. |
| Storage abstraction & atomicity | Services depend on `IPosStore`; `PosStorage` persists 8 flat files atomically via staged `before/`/`after/` commits with crash recovery. |
| Dependency injection | Services receive **non-owning references** at construction in `src/app/main.cpp`. |
| Pure data records | Structs in `src/pos/PosTypes.h` hold values only, separating state from service behavior. |
| Manager authentication | 4-digit PIN stored in the OS credential store via **`Qt6Keychain`** (`setInsecureFallback(false)`); paid-bill edits require a draft-bound `ManagerApproval`. |
| Categories & barcode lifecycle | 2-digit category IDs (`10`–`99`) prefix auto-allocated 6-digit barcodes; issued barcodes are tracked forever in `PosMeta.txt` and never reused. |
| Stock reservations & live repricing | `OnHold` orders **reserve** stock (`available = onHand - reserved`) and **reprice live** when resumed into **Current Order**. |
| Exact integer pricing & tax | 128-bit integer paisa/thousandths/basis-point math; 3-tier discounts (product, single active season, special `<= 8%`); post-discount percentage tax (FBR guidance); whole-PKR half-up final rounding. |
| Paid-bill edits & refunds | Allowed within **168 elapsed hours** of original payment with historical pricing, explicit sellable `restockQuantity`, `BillAdjustment` audit logs, and `Modified`/`Complete Refund` badges. |
| PDF lifecycle | A4 PDFs via `QPdfWriter` + `QSaveFile` without local file paths; auto-generated on paid checkout, replaced on edits, and safely deleted via `.pdf.archiving` staging on archive. |
| Analytics consistency | Archived orders are excluded from all 8 reports; `Payment Mix` shares sum to `100.00%`; `Top Ten Sold` and stock rankings separate Count and Weight items. |

The full decision history is in [`documentation/Decisions.md`](documentation/Decisions.md), [`documentation/Increment 2/Meeting Notes.md`](documentation/Increment%202/Meeting%20Notes.md), and [`documentation/Increment 3/Increment3proposal.md`](documentation/Increment%203/Increment3proposal.md).

---

## Team

| Member | Area of ownership | Assigned source files |
|---|---|---|
| **Zaryab** (P1) | Role-based desktop GUI, Launch/PIN/Settings/Reports UI, shared types, `ManagerPinService`, build setup & integration | `src/pos/PosTypes.h`, `src/app/main.cpp`, `src/app/ManagerPinService.h/.cpp`, `src/ui/PosWindow.h/.cpp`, `src/ui/ManagerCataloguePage.h/.cpp`, `src/ui/ReportsPage.h/.cpp`, `CMakeLists.txt`, `assets/` |
| **Nosher** (P2) | Categories, product catalogue, prefix barcode allocation/relabeling, PNG asset generation, and stock/reservation rules | `src/pos/ProductService.h/.cpp`, `src/barcode/BarcodeAssetService.h/.cpp` |
| **Khurram** (P3) | 8-file atomic storage engine, crash recovery, legacy catalogue import, ID sequencing, and analytics reporting | `src/storage/IPosStore.h`, `src/storage/PosStorage.h/.cpp`, `src/storage/IdGenerator.h/.cpp`, `src/pos/ReportService.h/.cpp` |
| **Rayyan** (P4) | Cart service, pricing/tax/rounding calculator, discount policy, and continuous camera scanning | `src/pos/CartService.h/.cpp`, `src/pos/PricingCalculator.h/.cpp`, `src/pos/DiscountService.h/.cpp`, `src/barcode/PosScanner.h/.cpp` |
| **Rayan Dar** (P5) | Checkout, held-order resume, paid-bill edits/refunds, order history/archiving, and A4 Bill PDF lifecycle | `src/pos/CheckoutService.h/.cpp`, `src/pos/HistoryService.h/.cpp`, `src/pos/BillPdfService.h/.cpp` |

---

## Documentation

### Increment 3 Specifications & Decision Log

- [`documentation/Increment 3/Increment3proposal.md`](documentation/Increment%203/Increment3proposal.md): complete Increment 3 scope, file formats, pricing/tax rules, workflows, and team plan
- [`documentation/Decisions.md`](documentation/Decisions.md): project architecture and design decisions register across Increments 1–3

### Increment 3 Diagrams

- [`documentation/Increment 3/Diagrams/eyeris_usecase.png`](documentation/Increment%203/Diagrams/eyeris_usecase.png): complete Eyeris POS use case diagram (`Cashier`, `Store Staff`, `Manager`, `Camera`, `OS Credential Store`)
- [`documentation/Increment 3/Diagrams/inc3_fig1.png`](documentation/Increment%203/Diagrams/inc3_fig1.png): Fig 1 — System Overview (package & service dependencies)
- [`documentation/Increment 3/Diagrams/inc3_fig2.png`](documentation/Increment%203/Diagrams/inc3_fig2.png): Fig 2 — Sales & Checkout Services class diagram
- [`documentation/Increment 3/Diagrams/inc3_fig3.png`](documentation/Increment%203/Diagrams/inc3_fig3.png): Fig 3 — Catalogue, Reporting, Access & Storage class diagram
- [`documentation/Increment 3/Diagrams/inc3_fig4.png`](documentation/Increment%203/Diagrams/inc3_fig4.png): Fig 4 — Barcode Scanning & Generation class diagram
- [`documentation/Increment 3/Diagrams/inc3_fig5.png`](documentation/Increment%203/Diagrams/inc3_fig5.png): Fig 5 — Catalogue & Pricing Records domain diagram

### Earlier Increments (Archive)

- [`documentation/Increment 2/`](documentation/Increment%202/): Increment 2 requirements, proposal, system & interface design, and meeting notes
- [`documentation/Increment 1/`](documentation/Increment%201/): Increment 1 requirements, program flow, and meeting notes

---

*Eyeris completes the three-increment journey from a scratch-built Code 128 barcode engine to a full-featured, role-secured retail POS, inventory, billing, and analytics desktop application.*
