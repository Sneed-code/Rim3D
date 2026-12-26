from compare import sheet
views=['city','B3','C3','C4','B3_street','C3_street','C4_street','market']
sheet([['inspection/'+v+'_'+l+'.png' for l in ['day','soft','dusk']] for v in views],'inspection/lights.jpg',512)
