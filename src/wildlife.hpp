#pragma once

#include <array>

enum class Model { Yolo11, OpenImages, MegaDetector, Yolo11s };

inline const char* animalName(Model model, int cls) {
    if (model == Model::Yolo11 || model == Model::Yolo11s) {
        static constexpr const char* names[] = {
            "bird", "cat", "dog", "horse", "sheep", "cow", "elephant", "bear", "zebra", "giraffe"
        };
        return cls >= 14 && cls <= 23 ? names[cls - 14] : nullptr;
    }
    if (model == Model::MegaDetector) return cls == 0 ? "animal" : nullptr;
    static constexpr auto names = [] {
        std::array<const char*, 601> n{};
        n[5]="Alpaca"; n[7]="Animal"; n[8]="Ant"; n[9]="Antelope"; n[11]="Armadillo";
        n[28]="Bat (Animal)"; n[33]="Bear"; n[35]="Bee"; n[38]="Beetle"; n[49]="Bird";
        n[51]="Blue jay"; n[69]="Brown bear"; n[71]="Bull"; n[75]="Butterfly";
        n[81]="Camel"; n[84]="Canary"; n[91]="Carnivore"; n[96]="Cat";
        n[98]="Caterpillar"; n[99]="Cattle"; n[102]="Centipede"; n[106]="Cheetah";
        n[108]="Chicken"; n[139]="Crab"; n[142]="Crocodile"; n[152]="Deer";
        n[160]="Dog"; n[163]="Dolphin"; n[167]="Dragonfly"; n[174]="Duck";
        n[176]="Eagle"; n[179]="Elephant"; n[184]="Falcon"; n[192]="Fish";
        n[206]="Fox"; n[209]="Frog"; n[215]="Giraffe"; n[219]="Goat";
        n[221]="Goldfish"; n[225]="Goose"; n[235]="Hamster"; n[239]="Harbor seal";
        n[246]="Hedgehog"; n[251]="Hippopotamus"; n[255]="Horse"; n[276]="Insect";
        n[277]="Invertebrate"; n[279]="Isopod"; n[282]="Jaguar (Animal)"; n[284]="Jellyfish";
        n[288]="Kangaroo"; n[297]="Koala"; n[300]="Ladybug"; n[307]="Leopard";
        n[313]="Lion"; n[315]="Lizard"; n[316]="Lobster"; n[319]="Lynx";
        n[320]="Magpie"; n[321]="Mammal"; n[326]="Marine invertebrates"; n[327]="Marine mammal";
        n[340]="Monkey"; n[341]="Moths and butterflies"; n[343]="Mouse"; n[346]="Mule";
        n[358]="Ostrich"; n[359]="Otter"; n[361]="Owl"; n[362]="Oyster";
        n[366]="Panda"; n[371]="Parrot"; n[379]="Penguin"; n[387]="Pig";
        n[398]="Polar bear"; n[402]="Porcupine"; n[411]="Rabbit"; n[412]="Raccoon";
        n[416]="Raven"; n[417]="Rays and skates"; n[418]="Red panda"; n[421]="Reptile";
        n[422]="Rhinoceros"; n[440]="Scorpion"; n[443]="Sea lion"; n[444]="Sea turtle";
        n[446]="Seahorse"; n[451]="Shark"; n[452]="Sheep"; n[454]="Shellfish";
        n[459]="Shrimp"; n[465]="Skunk"; n[469]="Snail"; n[470]="Snake";
        n[479]="Sparrow"; n[482]="Spider"; n[487]="Squid"; n[488]="Squirrel";
        n[491]="Starfish"; n[508]="Swan"; n[532]="Tick"; n[534]="Tiger";
        n[544]="Tortoise"; n[560]="Turkey"; n[561]="Turtle"; n[581]="Whale";
        n[596]="Woodpecker"; n[597]="Worm"; n[599]="Zebra";
        return n;
    }();
    return model == Model::OpenImages && cls >= 0 && cls < int(names.size()) ? names[cls] : nullptr;
}
