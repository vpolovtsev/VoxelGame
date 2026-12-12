"""Relief cuts in the Mercenaries donor's rest pose. All lengths are garment units."""
import numpy as np
from infantry_finish import INLAY, clamp, facing, unit


# The donor already has separate, matching outlines here. Cutting through the
# collar and deltoids with planes instead leaves slivers of shoulder on the head
# and a row of little wedges across the top of a turning sleeve.
COVER = ((458,527,608,778),(608,527,675,729))
PORTRAIT = COVER+((1,594,121,817),(1,930,41,992),(915,919,977,1024),
                  (121,594,175,709),(774,865,802,955),(771,606,802,860),(444,283,451,315))
SLEEVE = {-1: ((1,315,155,594),(701,1,820,289)),
           1: ((553,1,701,280),(679,317,806,605))}
GLOVE = {-1: ((292,842,396,954),(806,874,900,990)),
          1: ((1,818,105,930),(679,865,774,982))}


def panels(tris,boxes):
    u,v = tris[:,:,6:8].mean(1).T*1024
    mask = np.zeros(len(tris),bool)
    for l,t,r,b in boxes:
        mask |= (u>=l)&(u<r)&(v>=t)&(v<b)
    return mask


def unpick(tris,boxes):
    keep = panels(tris,boxes)
    panel = tris[keep]
    # Match by position, including across the seam on a wrapped UV island.
    _,ix = np.unique(panel[:,:,:3].reshape(-1,3),axis=0,return_inverse=True)
    pairs = ix.reshape(-1,3)[:,[0,1,1,2,2,0]].reshape(-1,2)
    _,first,count = np.unique(np.sort(pairs,axis=1),axis=0,return_index=True,return_counts=True)
    edges = panel[:,[0,1,1,2,2,0]].reshape(-1,2,8)[first[count==1]]
    return panel,tris[~keep],edges


def inlay(edges,center,normal):
    """Cut an unbroken facing across a moving seam. Project both sides into
    the same cloth offcut; the original UVs run around several disjoint islands."""
    tangent = unit(np.cross(normal,[0,0,1]))
    plane = np.stack((tangent,np.cross(normal,tangent)),axis=1)
    uv = (edges[:,:,:3]-center)@plane
    edges[:,:,6:] = INLAY+uv*((26/1024)/np.abs(uv).max())


def lining(edges,tip,axis,roll=False,cloth=False):
    """Turn a panel under into its neighbour. The outward normals on a donor
    sleeve face *away* from its cut end. Reusing them flips the cap triangles
    under backface culling, exposing the inside when the shoulder rolls."""
    axis = unit(axis)
    rim = edges.copy()
    delta = rim[:,:,:3]-tip
    radial = delta-(delta@axis)[:,:,None]*axis
    radial /= np.maximum(np.linalg.norm(radial,axis=2,keepdims=True),.05)
    rim[:,:,3:6] = axis+radial*(1.48 if roll else .57)
    if cloth:
        inlay(rim,tip,axis)
    out = []
    for a,b in rim:
        uv = INLAY if cloth else (a[6:]+b[6:])*.5
        c = np.array([*tip,*axis,*uv])
        if roll:
            d,e = .69*a+.31*c,.69*b+.31*c
            d[:3] += .081*axis
            e[:3] += .081*axis
            out.extend(((a,b,d),(d,b,e),(d,e,c)))
        else:
            out.append((a,b,c))
    return facing(out)


def armscye(upper,side):
    """Tuck the two square underarm corners into the fixed yoke. Round the
    sleeve and its return together, well inside the shoulder label seat."""
    p,n = upper[:,:,:3],upper[:,:,3:6]
    offset = p[:,:,1:3]-[7.11,.006]
    radius = np.maximum(np.linalg.norm(offset,axis=2),.05)
    free = clamp((1.119-side*p[:,:,0])*7)*clamp((radius-.25)*4)
    direction = offset/radius[:,:,None]
    p[:,:,1:3] -= (.58*free*np.maximum(radius-.502,0))[:,:,None]*direction
    n[:,:,0] += free*(-.47*side-n[:,:,0])
    n[:,:,1:3] += free[:,:,None]*(direction-n[:,:,1:3])


def _sleeve_cap(tris,side):
    """A full shoulder at the crown, pressed flat over the sewn label seat.
    Work on both shirtsleeves in rest space. Leave the armhole, inside of the
    arm and elbow cut alone; the game supplies the actual team marking."""
    p,n = tris[:,:,:3],tris[:,:,3:6]
    x,y,z = side*p[:,:,0],p[:,:,1],p[:,:,2]
    free = clamp((x-.879)*5)*clamp((y-6.57)*4)*clamp((1.78-x)*5)
    across = np.array([side*.654,.757,0])
    radial = ((x-.99)*.654+(y-7.22)*.757+.063)[:,:,None]*across
    radial[:,:,2] = z+.18
    radial /= np.maximum(np.linalg.norm(radial,axis=2,keepdims=True),.16)
    crown = free*(.066+.043*clamp((y-7.1)*3))
    p += crown[:,:,None]*radial
    n += (3*crown)[:,:,None]*radial

    # The shallow oblique facing is on the front quarter, not the lateral
    # extreme. Round back into the sleeve beyond the sides of the patch.
    normal = unit(np.array([side*.511,.443,.7367]))
    along = unit(np.array([side*.95,-.82,-.21]))
    cross = unit(np.cross(normal,along))
    d = p-[side*1.418,7.082,-.073]
    u,v,r = d@along,d@cross,d@normal
    seat = free*clamp((.54-abs(u))*7)*clamp((.42-abs(v))*8)*clamp((r+.18)*7)
    p -= (seat*(r+.012+.19*v*v))[:,:,None]*normal
    n += (.72*seat)[:,:,None]*(normal-n)


def sleeve_ease(tris,side,elbow,wrist):
    """Let out the lower sleeve. Tension runs diagonally from the bent elbow
    and dissipates on the inside. Keep both the armhole and wrist seam fixed."""
    _sleeve_cap(tris,side)
    p = tris[:,:,:3]
    axis = unit(wrist-elbow)
    across = unit(np.array([-side*axis[1],abs(axis[0]),0.]))
    front = np.cross(axis,across)*side
    d = p-elbow
    t = d@axis
    x,z = d@across+.098,d@front+.051
    radius = np.hypot(x,z)
    outer = x/np.maximum(radius,.05)
    roll = t+.23*z+.085*outer
    # Release through the triceps, a gathered elbow, then two staggered folds
    # on the forearm and an abrupt return into the sewn wristband.
    stations = [-.62,-.33,-.16,-.049,.036,.19,.31,.51,.62,.75,.91,1.08]
    cloth = [.0,.052,.033,.081,.025,.096,.067,.085,.025,.061,.041,.0]
    fullness = np.interp(roll,stations,cloth)
    depth = np.interp(roll-.045,stations,cloth)-np.interp(roll+.045,stations,cloth)
    ease = clamp((t+.60)*5)*clamp((1.012-t)*9)*(.86+.14*outer)
    ease *= clamp((side*p[:,:,0]-1.17)*4)*clamp((2.635-side*p[:,:,0])*7)
    radial = x[:,:,None]*across+z[:,:,None]*front
    p += radial*(ease*fullness/np.maximum(.12,radius))[:,:,None]
    tris[:,:,3:6] += (ease*depth*6)[:,:,None]*axis


def _hem(tris,h,side):
    # Collect the cut in texture order. Duplicate positions at the two ends of
    # the inseam are intentional, with a different UV on each side of the turn.
    edge = tris.reshape(-1,8)
    edge = np.unique(edge[abs(edge[:,1]-h)<1.e-6].round(9),axis=0)
    u = edge[:,6] if side<0 else -edge[:,7]
    order = np.argsort(u)
    return (u[order]-u.min())/np.ptp(u),edge[order]


def _join(out,a,b):
    # Zip a varying number of donor boundary edges to the new circular rows.
    ta,va = a
    tb,vb = b
    i = j = 0
    while i+1<len(ta) or j+1<len(tb):
        if j+1==len(tb) or (i+1<len(ta) and ta[i+1]<=tb[j+1]):
            out.append((va[i],vb[j],va[i+1]))
            i += 1
        else:
            out.append((va[i],vb[j],vb[j+1]))
            j += 1


def calf(bottom,top,side,low,high):
    """A bias-cut trouser between the original two hems. Leave every boot,
    ankle and knee vertex intact. Build opposing crests over ankle and calf;
    displace the crease itself, not just the normals of a straight tube."""
    lower = _hem(bottom,low,side)
    upper = _hem(top,high,side)
    turn = np.linspace(0,1,11)
    theta = (turn-.25)*2*np.pi
    x,z = np.sin(theta),np.cos(theta)
    def uv(edge):
        u,row = edge
        return np.column_stack([np.interp(turn,u,channel) for channel in row[:,6:].T])
    start,end = uv(lower),uv(upper)
    # Height, lateral/fore-aft cloth radii, bias, and local tuck. The two
    # ankles gather differently; pressure is on the outside of the bent leg.
    profile = ((.840,.397,.463,.034,.019),(.925,.442,.512,.060,.013),
               (1.007,.369,.442,.076,-.023),(1.111,.437,.490,.043,.031),
               (1.245,.458,.512,-.033,.021),(1.354,.402,.461,-.085,-.029),
               (1.464,.429,.492,-.112,.042),(1.689,.440,.527,.005,.013),
               (1.807,.391,.473,.062,-.034),(1.912,.424,.504,.052,.027))
    rows = []
    for h,rx,rz,bias,fold in profile:
        y = h+bias*(.70*x+side*.30*z)+.021*np.sin(3*theta+side+3*h)
        delta = fold*np.cos(2*theta+3*h+side)+.017*np.sin(3*theta+side-.78*h)
        # A full calf on the rear, and a softer straighter shin in front.
        px = .849-.028*(y-1.1)+(rx+delta)*x
        pz = -.215+.133*(y-.785)+(rz+delta)*z
        f = (y-low)/(high-low)
        rows.append(np.column_stack((side*px,y,pz,side*x,np.zeros_like(x),z,
                                     start+(end-start)*f[:,None])))
    skirt = np.stack(rows)
    # Slope of the actual diagonal folds, with the normals repeating at the
    # inseam; leave some of the smooth cloth direction on the sharp pinches.
    tangent = np.gradient(skirt[:,:,:3],axis=0)
    across = skirt[:,np.r_[1:10,0,1],:3]-skirt[:,np.r_[9,0:10],:3]
    normal = side*np.cross(across,tangent)
    skirt[:,:,3:6] += 2.6*normal/np.linalg.norm(normal,axis=2,keepdims=True)
    pairs = [lower,*((turn,row) for row in skirt),upper]
    out = []
    for a,b in zip(pairs,pairs[1:]):
        _join(out,a,b)
    return np.concatenate((bottom,facing(out),top))
