CXX ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I../tests/stubs -I..

PET_TEST_OBJS = build/pet_tests.o build/pet.o build/species_chirp.o build/thumb_format.o build/audio_stub.o
BATTLE_TEST_OBJS = build/battle_tests.o build/battle.o

.PHONY: test web-test clean

test: build/pet_tests build/battle_tests build/guess_tests build/rps_tests build/rps_sprite_tests build/recall_tests build/gather_tests build/inventory_list_tests build/daycare_visit_tests build/daycare_spacing_tests build/rest_standby_tests build/condition_chart_tests build/berry_flavors_tests build/cook_recipes_tests build/cook_grid_tests build/shop_selection_tests build/contest_layout_tests build/move_catalog_tests build/move_card_tests build/contest_round_tests build/contest_effect_tests web-test
	python3 pmd_walk_tests.py
	python3 daycare_sprite_tests.py
	python3 misc_transfer_tests.py
	python3 contest_moves_data_tests.py
	./build/pet_tests
	./build/battle_tests
	./build/guess_tests
	./build/rps_tests
	./build/rps_sprite_tests
	./build/recall_tests
	./build/gather_tests
	./build/inventory_list_tests
	./build/daycare_visit_tests
	./build/daycare_spacing_tests
	./build/rest_standby_tests
	./build/condition_chart_tests
	./build/berry_flavors_tests
	./build/cook_recipes_tests
	./build/cook_grid_tests
	./build/shop_selection_tests
	./build/contest_layout_tests
	./build/move_catalog_tests
	./build/move_card_tests
	./build/contest_round_tests
	./build/contest_effect_tests

web-test:
	node web_serial_tests.mjs

build:
	mkdir -p build

build/pet_tests: $(PET_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(PET_TEST_OBJS) -o $@

build/pet_tests.o: pet_tests.cpp ../pet.h ../dex.h | build
	$(CXX) $(CXXFLAGS) -c pet_tests.cpp -o $@

build/pet.o: ../pet.cpp ../pet.h ../dex.h ../audio.h | build
	$(CXX) $(CXXFLAGS) -c ../pet.cpp -o $@

build/species_chirp.o: ../species_chirp.cpp ../species_chirp.h ../dex.h | build
	$(CXX) $(CXXFLAGS) -c ../species_chirp.cpp -o $@

build/thumb_format.o: ../thumb_format.cpp ../thumb_format.h | build
	$(CXX) $(CXXFLAGS) -c ../thumb_format.cpp -o $@

build/audio_stub.o: audio_stub.cpp ../audio.h | build
	$(CXX) $(CXXFLAGS) -c audio_stub.cpp -o $@

build/battle_tests: $(BATTLE_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(BATTLE_TEST_OBJS) -o $@

build/battle_tests.o: battle_tests.cpp ../battle.h | build
	$(CXX) $(CXXFLAGS) -c battle_tests.cpp -o $@

build/battle.o: ../battle.cpp ../battle.h | build
	$(CXX) $(CXXFLAGS) -c ../battle.cpp -o $@

build/guess_tests: guess_tests.cpp ../guess_game.h | build
	$(CXX) $(CXXFLAGS) guess_tests.cpp -o $@

build/rps_tests: rps_tests.cpp ../rps_game.h | build
	$(CXX) $(CXXFLAGS) rps_tests.cpp -o $@

build/rps_sprite_tests: rps_sprite_tests.cpp ../rps_sprite.h | build
	$(CXX) $(CXXFLAGS) rps_sprite_tests.cpp -o $@

build/recall_tests: recall_tests.cpp ../recall_game.h ../dex.h | build
	$(CXX) $(CXXFLAGS) recall_tests.cpp -o $@

build/gather_tests: gather_tests.cpp ../gather_flow.h ../berry_catalog.h | build
	$(CXX) $(CXXFLAGS) gather_tests.cpp -o $@

build/inventory_list_tests: inventory_list_tests.cpp ../inventory_list.h ../berry_catalog.h | build
	$(CXX) $(CXXFLAGS) inventory_list_tests.cpp -o $@

build/daycare_visit_tests: daycare_visit_tests.cpp ../daycare_visit.h ../daycare_selection.h ../dex.h | build
	$(CXX) $(CXXFLAGS) daycare_visit_tests.cpp -o $@

build/daycare_spacing_tests: daycare_spacing_tests.cpp ../daycare_spacing.h ../rps_sprite.h | build
	$(CXX) $(CXXFLAGS) daycare_spacing_tests.cpp -o $@

build/rest_standby_tests: rest_standby_tests.cpp ../rest_standby.h | build
	$(CXX) $(CXXFLAGS) rest_standby_tests.cpp -o $@

build/condition_chart_tests: condition_chart_tests.cpp ../condition_chart.h | build
	$(CXX) $(CXXFLAGS) condition_chart_tests.cpp -o $@

build/berry_flavors_tests: berry_flavors_tests.cpp ../berry_flavors.h ../berry_catalog.h | build
	$(CXX) $(CXXFLAGS) berry_flavors_tests.cpp -o $@

build/cook_recipes_tests: cook_recipes_tests.cpp ../cook_recipes.h ../ingredient_catalog.h | build
	$(CXX) $(CXXFLAGS) cook_recipes_tests.cpp -o $@

build/cook_grid_tests: cook_grid_tests.cpp ../cook_grid.h ../cook_recipes.h | build
	$(CXX) $(CXXFLAGS) cook_grid_tests.cpp -o $@

build/shop_selection_tests: shop_selection_tests.cpp ../shop_selection.h ../ingredient_catalog.h | build
	$(CXX) $(CXXFLAGS) shop_selection_tests.cpp -o $@

build/contest_layout_tests: contest_layout_tests.cpp ../contest_layout.h | build
	$(CXX) $(CXXFLAGS) contest_layout_tests.cpp -o $@

build/move_catalog_tests: move_catalog_tests.cpp ../move_catalog.h ../tools/sdcard/contest-moves-dp-v2.bin | build
	$(CXX) $(CXXFLAGS) move_catalog_tests.cpp -o $@

build/move_card_tests: move_card_tests.cpp ../move_card.h | build
	$(CXX) $(CXXFLAGS) move_card_tests.cpp -o $@

build/contest_round_tests: contest_round_tests.cpp ../contest_round.h ../move_catalog.h ../tools/sdcard/contest-moves-dp-v2.bin | build
	$(CXX) $(CXXFLAGS) contest_round_tests.cpp -o $@

build/contest_effect_tests: contest_effect_tests.cpp ../contest_round.h ../move_catalog.h | build
	$(CXX) $(CXXFLAGS) contest_effect_tests.cpp -o $@

clean:
	rm -rf build
