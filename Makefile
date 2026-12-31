.PHONY: all host samples test test-input test-pinball-native clean

all:
	$(MAKE) -C src all

host:
	$(MAKE) -C src host

samples:
	sh test/hello16/build.sh
	sh test/dlgtest/build.sh
	sh test/mbtest/build.sh
	sh test/userstate/build.sh
	sh test/peekfilter/build.sh
	sh test/ordapi/build.sh
	sh test/focusrect/build.sh
	sh test/taskenum/build.sh
	sh test/apimem/build.sh
	sh test/doserr/build.sh
	sh test/mixedio/build.sh
	sh test/dpicaps/build.sh
	sh test/etoempty/build.sh
	sh test/etotext/build.sh
	sh test/exportcache/build.sh
	sh test/assetremap/build.sh
	sh test/settext/build.sh
	sh test/idstretch/build.sh
	sh test/packed4/build.sh
	sh test/nativeovl/build.sh
	sh test/metarec/build.sh
	sh test/metabit/build.sh
	sh test/clipview/build.sh
	sh test/delayclp/build.sh
	sh test/coldovl/build.sh
	sh test/assetovl/build.sh
	sh test/docovl/build.sh
	sh test/movtest/build.sh

test-input:
	python3 tests/elksrawkbdtest.py
	python3 tests/w16launchtest.py
	python3 tests/w16launchtest.py --low-ram

test: test-input host samples
	python3 tests/sfxframetest.py
	bash tests/hosttest.sh
	./src/w16host test/userstate/USERSTAT.EXE
	./src/w16host test/peekfilter/PEEKQA.EXE
	./src/w16host test/ordapi/ORDAPI.EXE
	./src/w16host test/focusrect/FOCUS.EXE
	./src/w16host test/taskenum/TASKENUM.EXE
	./src/w16host test/apimem/APIMEM.EXE
	./src/w16host test/doserr/DOSERR.EXE
	./src/w16host test/mixedio/MIXEDIO.EXE
	./src/w16host test/dpicaps/DPICAPS.EXE
	./src/w16host test/etoempty/ETOEMPTY.EXE
	./src/w16host test/etotext/ETOTEXT.EXE
	./src/w16host test/assetremap/ASREMAP.EXE
	./src/w16host test/settext/SETTEXT.EXE
	./src/w16host test/idstretch/IDSTR.EXE
	./src/w16host test/packed4/P4CHECK.EXE
	./src/w16host test/nativeovl/OVLTEST.EXE
	./src/w16host test/metarec/METATEST.EXE
	./src/w16host test/metabit/METABIT.EXE
	./src/w16host test/clipview/CLIPVIEW.EXE
	./src/w16host test/delayclp/DELAYCLP.EXE
	./src/w16host test/coldovl/COLDTEST.EXE
	./src/w16host test/assetovl/ASSETQA.EXE
	./src/w16host test/docovl/DOCQA.EXE
	python3 tests/censustest.py
	python3 tests/apiprofiletest.py
	python3 tests/smallprofiletest.py
	python3 tests/winminecputest.py
	python3 tests/winmineshiftstest.py
	python3 tests/winmine8088test.py
	python3 tests/mappingtest.py
	python3 tests/muldivtest.py
	python3 tests/rectvisibletest.py
	python3 tests/regionpolytest.py
	python3 tests/menucapacitytest.py
	python3 tests/dialogcapacitytest.py
	python3 tests/privdlgclasstest.py
	python3 tests/menustringtest.py
	python3 tests/stringresourcetest.py
	python3 tests/manysegtest.py
	python3 tests/iteratedtest.py
	python3 tests/resource_lifetimetest.py
	python3 tests/librarytest.py
	python3 tests/stableentrytest.py
	python3 tests/localheaptest.py
	python3 tests/filestest.py
	python3 tests/image_setup_test.py
	python3 tests/dibtest.py
	python3 tests/rle4rows.py
	python3 tests/registeredtest.py
	python3 tests/carettest.py
	python3 tests/timertest.py
	python3 tests/peekfiltertest.py
	python3 tests/focustest.py
	python3 tests/doubleclicktest.py
	python3 tests/lineddatest.py
	python3 tests/enumobjtest.py
	python3 tests/enumfonttest.py
	python3 tests/displayictest.py
	python3 tests/ansistrtest.py
	python3 tests/recttest.py
	python3 tests/adjustrecttest.py
	python3 tests/invertrecttest.py
	python3 tests/focusrecttest.py
	python3 tests/globaltest.py
	python3 tests/metabitstest.py
	python3 tests/clipboardtest.py
	python3 tests/clipboardgditest.py
	python3 tests/scrolltest.py
	python3 tests/scrolluitest.py
	python3 tests/childtest.py
	python3 tests/windowtexttest.py
	python3 tests/settextapitest.py
	python3 tests/windowenumtest.py
	python3 tests/desktoptest.py
	python3 tests/editcontroltest.py
	python3 tests/dlgentertest.py
	python3 tests/dlginitfocus.py
	python3 tests/dlgtabtest.py
	python3 tests/ordinaryapitest.py
	python3 tests/singleeditviewtest.py
	python3 tests/doscwdtest.py
	python3 tests/doserrtest.py
	python3 tests/multiedittest.py
	python3 tests/filelisttest.py
	python3 tests/textlayouttest.py
	python3 tests/statictexttest.py
	python3 tests/rasterfonttest.py
	python3 tests/nearbudgettest.py
	python3 tests/bitmaptest.py
	python3 tests/polygontest.py
	python3 tests/ovaltest.py
	python3 tests/polygonapitest.py
	python3 tests/dcstacktest.py
	python3 tests/owndccliptest.py
	python3 tests/lazydcstacktest.py
	python3 tests/palettetest.py
	python3 tests/devicecapstest.py
	python3 tests/brushorgtest.py
	python3 tests/setpixeltest.py
	python3 tests/dcorgtest.py
	python3 tests/getpixeltest.py
	python3 tests/readpixelbackendtest.py
	python3 tests/capturepixelstest.py
	python3 tests/packed4test.py
	python3 tests/missingtraptest.py
	python3 tests/startuptest.py
	python3 tests/consolelogtest.py
	python3 tests/nanoxenvtest.py
	python3 tests/cursortest.py
	python3 tests/childcliptest.py

# Required native release gate for the three distributable EPT profiles.
test-pinball-native:
	sh packaging/ept/check-pinball.sh

clean:
	$(MAKE) -C src clean
	rm -f test/*/*.EXE test/*/*.OBJ test/*/*.MAP test/*/*.RES test/dlgtest/dlgtest.ico test/dlgtest/nametab.bin
	rm -rf build
