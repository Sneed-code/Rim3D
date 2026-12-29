"a real woman's face nearest to a picture's measures, out of the 24 ways real faces differ (assets/people_faces): the forms between the measured lines come from people"
import glob,numpy as np,lab as L,fitface as FF,faces as F,rails as RA,ref
S=L.S; BASE0=FF.BASE.copy()
def modes():
    s='f' if ref.SEX=='f' else 'm'; n=sorted(glob.glob(L.R+f'assets/people_faces/*')); n=[x for x in n if x.endswith('.gz')]; return n
if __name__=='__main__': print(modes()[:3],len(modes()))
