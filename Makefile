.PHONY: all host samples test test-input clean

all:
	$(MAKE) -C src all

host:
	$(MAKE) -C src host

samples:
	sh test/hello16/build.sh
	sh test/dlgtest/build.sh
	sh test/mbtest/build.sh
	sh test/userstate/build.sh
	sh test/bitmapdim/build.sh
	sh test/fontface/build.sh
	sh test/caretblink/build.sh
	sh test/windowenum/build.sh
	sh test/justify/build.sh
	sh test/menuquery/build.sh

test-input:
	python3 tests/elksrawkbdtest.py

test: test-input host samples
	bash tests/hosttest.sh
	./src/w16host test/userstate/USERSTAT.EXE
	./src/w16host test/bitmapdim/BITDIM.EXE
	./src/w16host test/fontface/FONTFACE.EXE
	./src/w16host test/caretblink/CARETIME.EXE
	./src/w16host test/windowenum/WINENUM.EXE
	./src/w16host test/justify/JUSTIFY.EXE
	./src/w16host test/menuquery/MENUQ.EXE
	python3 tests/winminecputest.py
	python3 tests/winmineshiftstest.py
	python3 tests/winmine8088test.py
	python3 tests/mappingtest.py
	python3 tests/menucapacitytest.py
	python3 tests/dialogcapacitytest.py
	python3 tests/menustringtest.py
	python3 tests/stringresourcetest.py
	python3 tests/manysegtest.py
	python3 tests/librarytest.py
	python3 tests/localheaptest.py
	python3 tests/filestest.py
	python3 tests/doscwdtest.py
	python3 tests/image_setup_test.py
	python3 tests/dibtest.py
	python3 tests/rle4rows.py
	python3 tests/registeredtest.py
	python3 tests/carettest.py
	python3 tests/focustest.py
	python3 tests/doubleclicktest.py
	python3 tests/lineddatest.py
	python3 tests/enumobjtest.py
	python3 tests/enumfonttest.py
	python3 tests/displayictest.py
	python3 tests/ansistrtest.py
	python3 tests/recttest.py
	python3 tests/invertrecttest.py
	python3 tests/globaltest.py
	python3 tests/clipboardtest.py
	python3 tests/clipboardgditest.py
	python3 tests/scrolltest.py
	python3 tests/scrolluitest.py
	python3 tests/childtest.py
	python3 tests/windowtexttest.py
	python3 tests/editcontroltest.py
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
	python3 tests/palettetest.py
	python3 tests/devicecapstest.py
	python3 tests/brushorgtest.py
	python3 tests/setpixeltest.py
	python3 tests/dcorgtest.py
	python3 tests/getpixeltest.py
	python3 tests/readpixelbackendtest.py
	python3 tests/capturepixelstest.py
	python3 tests/missingtraptest.py
	python3 tests/startuptest.py
	python3 tests/consolelogtest.py
	python3 tests/nanoxenvtest.py
	python3 tests/cursortest.py
	python3 tests/childcliptest.py

clean:
	$(MAKE) -C src clean
	rm -f test/*/*.EXE test/*/*.OBJ test/*/*.MAP test/*/*.RES test/dlgtest/dlgtest.ico test/dlgtest/nametab.bin
	rm -rf build
