// SPDX-License-Identifier: Apache-2.0
R"panel(    // Date-only values and datetime-local use numeric wall-clock components.
    // Never parse them in the machine's timezone or normalize impossible days.
    const dateKinds=new Map([["date",1],["time",2],["datetime-local",3]]);
    const dateLabels=["","Date","Time","Date and time"];
    function fieldNumber(kind,value) {
        if (typeof value!=="string" || value.length>19) return NaN;
        const parts=/^(?:(\d{4})-(\d\d)-(\d\d))?(T)?(?:(\d\d):(\d\d)(?::(\d\d))?)?$/.exec(value);
        if (!parts || !!parts[1] !== (kind!==2) || !!parts[4] !== (kind===3) ||
            !!parts[5] !== (kind!==1)) return NaN;
        const year=Number(parts[1]??1970), month=Number(parts[2]??1), day=Number(parts[3]??1);
        const hour=Number(parts[5]??0), minute=Number(parts[6]??0), second=Number(parts[7]??0);
        if (year<1601 || month<1 || month>12 || day<1 || day>31 ||
            hour>23 || minute>59 || second>59) return NaN;
        const ms=Date.UTC(year,month-1,day,hour,minute,second);
        if (new Date(ms).getUTCDate()!==day) return NaN;
        return ms;
    }
    function validDateInput(kind,value,props) {
        if (value==="") return !props.required;
        const ms=fieldNumber(kind,value);
        if (!Number.isFinite(ms)) return false;
        const min=fieldNumber(kind,props.min), max=fieldNumber(kind,props.max);
        if (kind===2 && min>max ? ms<min && ms>max : ms<min || ms>max) return false;
        if (props.step==="any") return true;
        const n=Number(props.step);
        const step=kind===1 ? (n>0?n:1)*86400000 : (n>0?n:60)*1000;
        const initial=fieldNumber(kind,props.defaultValue??props.value);
        const base=Number.isFinite(min)?min:Number.isFinite(initial)?initial:0;
        return Number.isSafeInteger(step) && step>0 && (ms-base)%step===0;
    }
)panel"
