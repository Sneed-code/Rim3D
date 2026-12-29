import sys; from PIL import Image
n=sys.argv[1:]; T=[Image.open(f'c_{i}.png') for i in n]; T=[t.resize((t.width*500//t.height,500)) for t in T]; o=Image.new('RGB',(max(t.width for t in T),500*len(T))); [o.paste(t,(0,500*i)) for i,t in enumerate(T)]; o.save('/tmp/z.png'); print(o.size)
