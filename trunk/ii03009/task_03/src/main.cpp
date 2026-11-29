/// @file main.cpp
/// @brief Замкнутая система управления с ПИД-регулятором для объектов варианта 8:
/// Model 1.8, Model 2.10, Model 3.2.

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

#include "../../task_01/src/Model.h"
#include "../../task_01/src/Model1_8.h"
#include "../../task_01/src/Model2_10.h"
#include "../../task_01/src/Model3_2.h"
#include "pid_regulator.h"
#include "stability.h"

double readDouble(const std::string& prompt);
int readInt(const std::string& prompt, int minValue, int maxValue);
std::unique_ptr<Model> makePlant(int choice);
PidRegulator makeRegulator();
void chooseMode(int& mode, int& steps, double& eps);
void runLoop(Model& plant, PidRegulator& pid, double w, int mode, int steps,
             double eps, std::ofstream& csv);

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::remove("pid_result.csv");

    std::cout << "ЛР3. ПИД-регулятор, вариант 8. Выберите объект управления:" << std::endl;
    std::cout << " 1 - модель 1.8 (линейная): y(t+1) = a1*y(t) + a2*y(t-1) + b1*u(t) + b2*u(t-1)" << std::endl;
    std::cout << " 2 - модель 2.10 (нелинейная): y(t+1) = a*tanh(y(t)) + b*u(t)^3" << std::endl;
    std::cout << " 3 - модель 3.2 (интегрирующая): y(t+1) = y(t) + b*u(t)" << std::endl;
    const int choice = readInt("Ваш выбор: ", 1, 3);

    std::unique_ptr<Model> plant = makePlant(choice);
    if (!plant) {
        std::cout << "Симуляция отменена." << std::endl;
        return 0;
    }

    PidRegulator pid = makeRegulator();

    const double w = readDouble("Задание w = ");

    int mode = 1;
    int steps = 0;
    double eps = 0.0;
    chooseMode(mode, steps, eps);

    std::cout << std::endl;
    std::cout << "  такт |  задание w |   ошибка e |  управл. u |   выход y" << std::endl;
    std::cout << std::string(62, '=') << std::endl;

    std::ofstream csv("pid_result.csv");
    if (!csv) {
        std::cout << "Ошибка: не удалось создать pid_result.csv" << std::endl;
        return 1;
    }
    csv << "t;w;e;u;y" << std::endl;
    csv << std::fixed << std::setprecision(4);

    runLoop(*plant, pid, w, mode, steps, eps, csv);
    csv.close();

    std::cout << std::string(62, '=') << std::endl;
    std::cout << "Таблица записана в pid_result.csv" << std::endl;
    std::cout << "График: python plot.py" << std::endl;
    return 0;
}

std::unique_ptr<Model> makePlant(int choice) {
    if (choice == 1) {
        std::cout << std::endl << "Модель 1.8. Коэффициенты:" << std::endl;
        const double a1 = readDouble("  a1 = ");
        const double a2 = readDouble("  a2 = ");
        const double b1 = readDouble("  b1 = ");
        const double b2 = readDouble("  b2 = ");

        std::cout << std::endl;
        printStabilityCheck(a1, a2, std::cout);
        std::cout << std::endl;

        if (!stable18(a1, a2)) {
            std::cout << "Объект неустойчив. Продолжить симуляцию? (y/n): ";
            std::string answer;
            std::cin >> answer;
            if (!(answer == "y" || answer == "Y")) {
                return nullptr;
            }
        }
        return std::make_unique<Model1_8>(a1, a2, b1, b2);
    }

    if (choice == 2) {
        std::cout << std::endl << "Модель 2.10. Коэффициенты:" << std::endl;
        const double a = readDouble("  a = ");
        const double b = readDouble("  b = ");
        return std::make_unique<Model2_10>(a, b);
    }

    std::cout << std::endl << "Модель 3.2. Параметры:" << std::endl;
    const double b = readDouble("  b = ");
    return std::make_unique<Model3_2>(b);
}

PidRegulator makeRegulator() {
    std::cout << std::endl << "Настройка ПИД-регулятора:" << std::endl;
    const double kp = readDouble("  Kp = ");
    const double ki = readDouble("  Ki = ");
    const double kd = readDouble("  Kd = ");

    double dt = 0.0;
    while (true) {
        dt = readDouble("  dt (шаг квантования) = ");
        if (dt > 0.0) break;
        std::cout << "Шаг dt должен быть положительным!" << std::endl;
    }

    double uMin = 0.0;
    double uMax = 0.0;
    while (true) {
        uMin = readDouble("  uMin = ");
        uMax = readDouble("  uMax = ");
        if (uMin < uMax) break;
        std::cout << "uMin должен быть меньше uMax!" << std::endl;
    }
    return PidRegulator(kp, ki, kd, dt, uMin, uMax);
}

void chooseMode(int& mode, int& steps, double& eps) {
    std::cout << std::endl << "Режим симуляции:" << std::endl;
    std::cout << " 1 - режим А: фиксированное число тактов n" << std::endl;
    std::cout << " 2 - режим Б: до установления |e| < eps" << std::endl;
    mode = readInt("Ваш выбор: ", 1, 2);

    if (mode == 1) {
        steps = readInt("Число тактов n: ", 1, 100000);
    } else {
        while (true) {
            eps = readDouble("Точность eps: ");
            if (eps > 0.0) break;
            std::cout << "eps должна быть положительной!" << std::endl;
        }
        steps = 100000;
    }
}

void runLoop(Model& plant, PidRegulator& pid, double w, int mode, int steps,
             double eps, std::ofstream& csv) {
    double y = 0.0;
    double uPrev1 = 0.0;
    double uPrev2 = 0.0;
    bool reached = false;

    for (int t = 0; t < steps; ++t) {
        const double e = w - y;
        const double u = pid.compute(w, y);
        y = plant.calculateStep(u, uPrev1, uPrev2);

        uPrev2 = uPrev1;
        uPrev1 = u;

        std::cout << std::setw(6)  << t << " |"
                  << std::setw(11) << std::fixed << std::setprecision(4) << w << "  |"
                  << std::setw(11) << e << "  |"
                  << std::setw(11) << u << "  |"
                  << std::setw(11) << y << std::endl;
        csv << t << ";" << w << ";" << e << ";" << u << ";" << y << std::endl;

        if (mode == 2 && std::fabs(e) < eps) {
            reached = true;
            break;
        }
    }

    std::cout << std::endl;
    if (mode == 2) {
        if (reached)
            std::cout << "Установившийся режим достигнут: |e| < eps." << std::endl;
        else
            std::cout << "ВНИМАНИЕ: |e| >= eps за отведённые такты." << std::endl;
    }
}

double readDouble(const std::string& prompt) {
    for (;;) {
        std::cout << prompt;
        if (double value{}; std::cin >> value) return value;
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Это не число, попробуйте ещё раз." << std::endl;
    }
}

int readInt(const std::string& prompt, int minValue, int maxValue) {
    for (;;) {
        std::cout << prompt;
        if (int value{}; (std::cin >> value) && value >= minValue && value <= maxValue) return value;
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Нужно целое число от " << minValue << " до " << maxValue << "!" << std::endl;
    }
}