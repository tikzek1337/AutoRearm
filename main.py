numbers = [1, 2, 3, 4, 5]
pairs = []

for i in range(0, len(numbers), 2):
    if i + 1 < len(numbers):
        pairs.append((numbers[i], numbers[i + 1]))
    else:
        pairs.append((numbers[i],))

print("Список пар чисел:", pairs)